import { createArtifactCache, estimateJsonBytes } from './artifact-cache.js';
import type { FlowGraph, FlowNodeArtifact, FlowNodeReport, FlowParameters, RunSnapshot, Schema } from './contracts.js';
import { digest } from './digest.js';
import { createFlowPreviews } from './flow-previews.js';
import { partialOutputs } from './partial-outputs.js';
import type { NodeDefinition, RegisteredAlgorithm } from './registry.js';
import { prepareFlow, type CompiledNode } from './validate-flow.js';

export interface RunnerOptions {
  readonly concurrency?: 1 | 2;
  readonly cacheResults?: boolean;
  readonly inspection?: boolean;
  /** Enable streaming consumers, lightweight computation and provisional inspection views. */
  readonly streaming?: boolean;
  /**
   * Receives an exception thrown by a run's update callback, so a failing subscriber cannot fail the run.
   * Without a handler the exception is rethrown outside the run and surfaces as an uncaught error.
   */
  readonly onUpdateError?: (error: unknown) => void;
}

/** A compiled step whose algorithm can run. */
export type RunnableNode<Ports, Context> = CompiledNode<Ports, RegisteredAlgorithm<Ports, Context>>;

type CachedArtifact<Ports> = Omit<FlowNodeArtifact<Ports>, 'nodeId' | 'port'>;

const progressIntervalMs = 100;

function rethrowLater(error: unknown) {
  queueMicrotask(() => { throw error; });
}

/** Read a step's inputs from the artifacts of the steps connected to it. */
function resolveInputs<Ports, Context>(
  { definition, producers }: RunnableNode<Ports, Context>, artifacts: ReadonlyMap<string, FlowNodeArtifact<Ports>>,
  prefix?: FlowNodeArtifact<Ports>,
) {
  const values: Record<string, Ports[Schema<Ports>] | undefined> = Object.create(null);
  const inputKeys: Record<string, string> = Object.create(null);
  let blocked: string | undefined;
  for (const [port, spec] of Object.entries(definition.inputs)) {
    const producer = producers.get(port);
    const artifact = producer === undefined ? undefined : artifacts.get(producer) ?? (prefix?.nodeId === producer ? prefix : undefined);
    values[port] = artifact?.outcome.status === 'ok' ? artifact.outcome.value : undefined;
    inputKeys[port] = artifact ? `${artifact.outcome.status}:${artifact.key}` : 'unbound';
    if (!spec.optional && artifact?.outcome.status !== 'ok') {
      blocked ??= `${port} needs ${producer ?? 'a connection'}${artifact ? ` (${artifact.outcome.reason})` : ''}.`;
    }
  }
  return { values, inputKeys, blocked };
}

export function createFlowRunner<Ports, Context extends { readonly source: unknown }>(
  registry: ReadonlyMap<string, NodeDefinition<Ports, Context>>,
  context: Context, provenance: FlowParameters = {}, options: RunnerOptions = {},
) {
  return createProjectedFlowRunner(registry, context, provenance, options, (snapshot) => snapshot);
}

/**
 * A domain adapter can derive a public result without enabling inspection or copying intermediate values.
 * `project` runs for every published snapshot. An exception it throws rejects the run.
 */
export function createProjectedFlowRunner<Ports, Context extends { readonly source: unknown }, Result>(
  registry: ReadonlyMap<string, NodeDefinition<Ports, Context>>,
  context: Context, provenance: FlowParameters,
  { concurrency = 1, cacheResults = true, inspection = false, streaming = false, onUpdateError = rethrowLater }: RunnerOptions,
  project: (
    snapshot: RunSnapshot<Ports, Context['source']>,
    nodes: ReadonlyMap<string, RunnableNode<Ports, Context>>,
    artifacts: ReadonlyMap<string, FlowNodeArtifact<Ports>>,
  ) => Result,
) {
  const scope = digest([context.source, provenance]);
  const cache = createArtifactCache<CachedArtifact<Ports>>();
  const unsettled = new Set<Promise<void>>();
  let active: AbortController | undefined;
  let disposed = false;

  function remember(artifact: CachedArtifact<Ports>) {
    if (!cacheResults) return;
    const size = estimateJsonBytes(artifact.outcome);
    if (size !== undefined) cache.remember(artifact.key, artifact, size);
  }

  async function runGraph(input: FlowGraph, update: (snapshot: Result) => void, controller: AbortController): Promise<Result> {
    const { signal } = controller;
    const origin = performance.now();
    const elapsed = () => performance.now() - origin;
    let cancelledAt: number | undefined;
    const reports = new Map<string, FlowNodeReport>();
    const artifacts = new Map<string, FlowNodeArtifact<Ports>>();
    const plan = prepareFlow(input, registry, concurrency, streaming ? (algorithm) => algorithm : undefined);
    const session = plan.ok ? plan.session : undefined;
    function abort() {
      session?.cancel();
      if (inspection) cancelledAt = elapsed();
    }
    signal.addEventListener('abort', abort, { once: true });
    const base = { schemaVersion: 1 as const, id: crypto.randomUUID(), graph: plan.parsed ?? input, source: context.source, provenance };
    const compiled = new Map(plan.ok ? plan.order.map((entry) => [entry.node.id, entry]) : []);
    let projectionFailure: { error: unknown } | undefined;
    const partial = partialOutputs(artifacts, signal);
    const previews = createFlowPreviews(streaming ? [...compiled.values()] : [], context, base.id,
      artifacts, partial.latest, reports, inspection, elapsed);
    let firstPrefix = Promise.withResolvers<void>();

    function markReady() {
      if (!inspection) return;
      const now = elapsed();
      // Record readiness even while all dispatch slots are occupied.
      for (const id of compiled.keys()) {
        const report = reports.get(id);
        if (report?.status === 'waiting' && report.readyMs === undefined
          && session?.ready(id)) {
          reports.set(id, { ...report, readyMs: now });
        }
      }
    }

    function snapshot(phase: RunSnapshot<Ports, Context['source']>['phase'], diagnostics?: readonly string[]): Result {
      // Match downstream inspection: the operation's own partial takes priority over its fallback preview.
      const visible = phase === 'running' && (partial.latest.size || previews.latest.size)
        ? new Map([...artifacts, ...previews.latest, ...partial.latest]) : artifacts;
      return project({
        ...base, phase, diagnostics, nodes: [...reports.values()],
        ...(inspection && {
          elapsedMs: elapsed(),
          artifacts: [...visible.values()],
        }),
        resolvedGraph: plan.ok ? plan.graph : undefined,
      }, compiled, visible);
    }

    function publish(state: Result) {
      if (active === controller && !disposed) {
        try {
          update(state);
        } catch (error) {
          onUpdateError(error);
        }
      }
      return state;
    }

    function publishRunning() {
      let state: Result;
      try {
        state = snapshot('running');
      } catch (error) {
        // Progress can arrive from a worker callback. Reject the run after its jobs have stopped.
        projectionFailure = { error };
        controller.abort(error);
        return;
      }
      publish(state);
    }

    async function runNode(step: RunnableNode<Ports, Context>, sourceKey: string, prefix?: FlowNodeArtifact<Ports>) {
      const { node, definition, algorithm } = step;
      signal.throwIfAborted();
      let { values, inputKeys, blocked } = resolveInputs(step, artifacts, prefix);
      const artifactKey = () => digest([sourceKey, node.contract, definition.output.schema, node.algorithm, node.params, inputKeys]);
      let key = await artifactKey();
      signal.throwIfAborted();
      const readyMs = reports.get(node.id)?.readyMs;
      let report = { id: node.id, artifactKey: key, inputKeys, ...(inspection && { readyMs }) };
      let artifact = blocked || prefix ? undefined : cache.recall(key);
      const reused = artifact !== undefined;
      const start = performance.now();
      let invocation: { startedMs?: number; finishedMs?: number } = {};
      if (!artifact) {
        let outcome: CachedArtifact<Ports>['outcome'];
        if (blocked) {
          outcome = { status: 'blocked', reason: blocked };
        } else {
          if (inspection) invocation = { startedMs: reports.get(node.id)?.startedMs ?? elapsed() };
          reports.set(node.id, { ...report, ...invocation, status: 'running' });
          previews.refresh(new Set(), node.id);
          publishRunning();
          signal.throwIfAborted();
          let lastProgressMs = -Infinity;
          try {
            outcome = await algorithm.run(values, node.params, {
              ...context, signal,
              ...(streaming && { publishPartial(value: Ports[Schema<Ports>]) {
                if (signal.aborted || reports.get(node.id)?.status !== 'running') return;
                if (!session?.partial(node.id)) return;
                const first = !partial.latest.has(node.id);
                partial.publish({ nodeId: node.id, port: definition.output.port, key, schema: definition.output.schema,
                  outcome: { status: 'ok', value } });
                previews.refresh(new Set([node.id]));
                if (first) {
                  markReady();
                  firstPrefix.resolve();
                  firstPrefix = Promise.withResolvers<void>();
                }
                publishRunning();
              } }),
              ...(prefix && { inputUpdates(port: string) {
                if (port !== algorithm.streamInput) throw new Error(`Input ${port} does not accept streaming updates.`);
                return partial.updates(prefix.nodeId) as AsyncIterable<Exclude<Ports[Schema<Ports>], undefined>>;
              } }),
              onProgress(done, total) {
                const now = performance.now();
                if (signal.aborted || reports.get(node.id)?.status !== 'running'
                  || now - lastProgressMs < progressIntervalMs && done !== total || !session?.progress(node.id)) return;
                lastProgressMs = now;
                reports.set(node.id, { ...report, ...invocation, status: 'running', done, total, timingMs: now - start });
                publishRunning();
              },
            });
          } catch (error) {
            outcome = { status: 'execution-error', reason: error instanceof Error ? error.message : 'Execution could not finish.' };
          }
          // A prefix can be inspected immediately, but the upstream terminal outcome governs dependencies and caching.
          if (prefix) {
            await jobs.get(prefix.nodeId);
            ({ inputKeys, blocked } = resolveInputs(step, artifacts));
            if (blocked) {
              key = await artifactKey();
              report = { ...report, inputKeys, artifactKey: key };
              outcome = { status: 'blocked', reason: blocked };
            }
          }
          if (inspection) {
            invocation = { ...invocation, finishedMs: elapsed() };
            if (signal.aborted) reports.set(node.id, { ...reports.get(node.id)!, ...invocation });
          }
          signal.throwIfAborted();
        }
        artifact = { key, schema: definition.output.schema, outcome };
      }
      const { outcome } = artifact;
      session!.finish(node.id, outcome.status);
      if (!reused && (outcome.status === 'ok' || outcome.status === 'insufficient-evidence')) remember(artifact);
      artifacts.set(node.id, { ...artifact, nodeId: node.id, port: definition.output.port });
      partial.finish(node.id);
      const changed = new Set([node.id]);
      if (outcome.status !== 'ok') {
        // Retract descendants before publishing the failed node, even if a consumer is still unwinding.
        for (const [id, consumer] of compiled) {
          const port = consumer.algorithm.streamInput;
          const producer = port && consumer.producers.get(port);
          if (producer && changed.has(producer) && partial.latest.has(id)) {
            partial.finish(id);
            changed.add(id);
          }
        }
      }
      const status = outcome.status === 'execution-error' ? 'failed' : outcome.status === 'blocked' ? 'blocked'
        : reused ? 'reused' : outcome.status === 'ok' ? 'complete' : 'unavailable';
      const code = outcome.status === 'ok' || outcome.status === 'blocked' ? undefined : outcome.code;
      reports.set(node.id, {
        ...report, ...invocation, status, timingMs: performance.now() - start,
        ...(inspection && { finishedMs: invocation.finishedMs ?? elapsed() }),
        outcome: outcome.status === 'blocked' ? undefined : outcome.status,
        reason: outcome.status === 'ok' ? undefined : outcome.reason,
        ...(code !== undefined && { code }),
      });
      previews.refresh(changed);
      markReady();
      publishRunning();
    }

    const jobs = new Map<string, Promise<string>>();
    try {
      if (!plan.ok) return publish(snapshot('failed', plan.diagnostics));
      for (const { id } of plan.graph.nodes) reports.set(id, { id, status: 'waiting' });
      markReady();
      publishRunning();
      const sourceKey = await scope;
      for (;;) {
        signal.throwIfAborted();
        const published = firstPrefix.promise;
        for (let id = plan.session.next(); id !== undefined; id = plan.session.next()) {
          const step = compiled.get(id)!;
          const producer = step.algorithm.streamInput && step.producers.get(step.algorithm.streamInput);
          const prefix = producer ? partial.latest.get(producer) : undefined;
          jobs.set(id, runNode(step, sourceKey, prefix).then(() => step.node.id));
        }
        if (!jobs.size) {
          if (artifacts.size !== compiled.size) throw new Error('The workflow has no steps ready to run.');
          break;
        }
        const finished = await Promise.race([...jobs.values(), published]);
        if (finished !== undefined) jobs.delete(finished);
      }
      signal.throwIfAborted();
    } catch (error) {
      const cancelled = signal.aborted;
      if (!cancelled) controller.abort(error);
      await Promise.allSettled(jobs.values());
      if (projectionFailure) throw projectionFailure.error;
      // A run that stops early leaves no step waiting or running, whether it was cancelled or failed.
      for (const [id, report] of reports) {
        if (report.status === 'waiting' || report.status === 'running') reports.set(id, {
          ...report, status: 'cancelled',
          ...(inspection && { finishedMs: report.finishedMs ?? cancelledAt ?? elapsed() }),
        });
      }
      if (!cancelled) return publish(snapshot('failed', [error instanceof Error ? error.message : 'Execution could not finish.']));
      return publish(snapshot('cancelled'));
    } finally {
      signal.removeEventListener('abort', abort);
      partial.dispose();
    }
    return publish(snapshot([...reports.values()].some(({ status }) => status === 'failed') ? 'failed' : 'complete'));
  }

  /** Starting a run supersedes the active one without waiting for its algorithms to stop. */
  async function run(input: FlowGraph, update: (snapshot: Result) => void): Promise<Result> {
    if (disposed) throw new Error('This workflow session has closed.');
    active?.abort();
    const controller = new AbortController();
    active = controller;
    const settled = Promise.withResolvers<void>();
    unsettled.add(settled.promise);
    try {
      return await runGraph(input, update, controller);
    } finally {
      if (active === controller) active = undefined;
      unsettled.delete(settled.promise);
      settled.resolve();
    }
  }

  return {
    run,
    /** Resolves once every run that was started, including superseded ones, has stopped. */
    cancel(): Promise<void> {
      active?.abort();
      return Promise.all(unsettled).then(() => undefined);
    },
    dispose() {
      disposed = true;
      active?.abort();
      cache.clear();
    },
  };
}
