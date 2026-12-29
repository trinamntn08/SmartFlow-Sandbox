import type { FlowNodeArtifact, FlowNodeReport, Schema } from './contracts.js';
import type { RunnableNode } from './run-flow.js';

/** Recompute wired inspection views on evidence changes, in topological order. */
export function createFlowPreviews<Ports, Context>(
  steps: readonly RunnableNode<Ports, Context>[], context: Context, runId: string,
  final: ReadonlyMap<string, FlowNodeArtifact<Ports>>, streams: ReadonlyMap<string, FlowNodeArtifact<Ports>>,
  reports: Map<string, FlowNodeReport>, inspection: boolean, elapsed: () => number,
) {
  const stages = new Map(steps.map((step) => [step.node.id, step]));
  const views = steps.filter(({ algorithm }) => algorithm.preview).map((step) => {
    const ancestors = new Set(step.producers.values());
    for (const id of ancestors) {
      for (const parent of stages.get(id)!.producers.values()) ancestors.add(parent);
    }
    return { step, ancestors, active: false };
  });
  const latest = new Map<string, FlowNodeArtifact<Ports>>();

  function refresh(changed: Set<string>, startedNode?: string) {
    for (const view of views) {
      const { node, algorithm, definition, producers } = view.step;
      const { id } = node;
      if (final.has(id)) {
        latest.delete(id);
        continue;
      }
      // Wait until real work starts on this branch. Entirely cached runs never invoke a preview.
      const activated = !view.active && startedNode !== undefined && view.ancestors.has(startedNode);
      if (activated) view.active = true;
      if (!view.active || !activated && ![...producers.values()].some((producer) => changed.has(producer))) continue;
      const values: Record<string, Ports[Schema<Ports>] | undefined> = Object.create(null);
      let requiredReady = true;
      let pending = false;
      for (const [port, spec] of Object.entries(definition.inputs)) {
        const producer = producers.get(port);
        const terminal = producer === undefined ? undefined : final.get(producer);
        const output = producer === undefined ? undefined : terminal ?? streams.get(producer) ?? latest.get(producer);
        const available = output?.outcome.status === 'ok';
        values[port] = available ? output.outcome.value : undefined;
        if (!available && !spec.optional) requiredReady = false;
        if (producer && !terminal) pending = true;
      }
      const started = elapsed();
      let value;
      if (pending && requiredReady) {
        // A preview cannot fail the terminal algorithm. Retract its view on unsuitable intermediate data.
        try { value = algorithm.preview!(values, node.params, context); } catch { value = undefined; }
      }
      if (value === undefined) {
        if (latest.delete(id)) changed.add(id);
        continue;
      }
      const previous = reports.get(id)!;
      reports.set(id, { ...previous, status: 'running', ...(inspection && {
        readyMs: previous.readyMs ?? started, startedMs: previous.startedMs ?? started,
      }) });
      latest.set(id, { nodeId: id, port: definition.output.port, schema: definition.output.schema,
        key: `preview:${runId}:${id}`, outcome: { status: 'ok', value } });
      changed.add(id);
    }
  }
  return { latest, refresh };
}
