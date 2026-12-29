import type { Endpoint, FlowGraph, FlowNode, FlowParameters, Json, VersionRef } from './contracts.js';
import { connectionCode, createSandboxSession, portableLimits, proposeConnection, type StreamingPolicy } from './sandbox.js';
import type { AlgorithmContract, NodeContract } from './registry.js';

export interface CompiledNode<Ports, A extends AlgorithmContract = AlgorithmContract> {
  readonly node: FlowNode;
  readonly definition: NodeContract<Ports, A>;
  readonly algorithm: A;
  /** Input port to the ID of the node connected to it. */
  readonly producers: ReadonlyMap<string, string>;
}

/** `parsed` is the graph as read. `graph` has every algorithm's default parameters filled in. */
export type CompiledFlow<Ports, A extends AlgorithmContract = AlgorithmContract> =
  | { readonly ok: true; readonly parsed: FlowGraph; readonly graph: FlowGraph; readonly order: readonly CompiledNode<Ports, A>[] }
  | { readonly ok: false; readonly parsed?: FlowGraph; readonly diagnostics: readonly string[] };

interface DraftNode<Ports, A extends AlgorithmContract> extends CompiledNode<Ports, A> {
  readonly producers: Map<string, string>;
  readonly rejectedInputs: Set<string>;
}

/** The largest graph the reader accepts. Editors use the same limits. */
export const flowLimits = Object.freeze({ nodes: portableLimits.nodes, edges: portableLimits.edges });
const idPattern = /^[a-zA-Z0-9][a-zA-Z0-9_.-]{0,79}$/;
const identifier = (value: unknown): value is string => typeof value === 'string' && idPattern.test(value);
const record = (value: unknown): value is Record<string, unknown> => !!value && typeof value === 'object'
  && (Object.getPrototypeOf(value) === Object.prototype || Object.getPrototypeOf(value) === null);
const version = (value: unknown): value is VersionRef => record(value) && identifier(value.id)
  && typeof value.version === 'number' && Number.isSafeInteger(value.version) && value.version > 0;
const endpoint = (value: unknown): value is Endpoint => record(value) && identifier(value.node) && identifier(value.port);

function json(value: unknown, depth = 0): value is Json {
  if (depth > 8) return false;
  if (value === null || typeof value === 'boolean' || typeof value === 'string') return true;
  if (typeof value === 'number') return Number.isFinite(value);
  if (Array.isArray(value)) return value.length <= 64 && value.every((item) => json(item, depth + 1));
  return record(value) && Object.keys(value).length <= 64 && Object.values(value).every((item) => json(item, depth + 1));
}

function parameters(value: unknown): value is FlowParameters {
  return record(value) && json(value);
}

/** Read the legacy TypeScript runner contract. Native schema 2 documents use stepType rather than contract. */
export function readFlowGraph(value: unknown): FlowGraph {
  if (!record(value) || value.schemaVersion !== 1) throw new Error('Choose a workflow with schema version 1.');
  if (!identifier(value.id)) throw new Error('The workflow needs an ID of letters, digits, dots, hyphens or underscores.');
  if (!Array.isArray(value.nodes) || value.nodes.length < 1 || value.nodes.length > flowLimits.nodes) {
    throw new Error(`A workflow needs 1 to ${flowLimits.nodes} steps.`);
  }
  if (!Array.isArray(value.edges) || value.edges.length > flowLimits.edges) {
    throw new Error(`A workflow can have at most ${flowLimits.edges} connections.`);
  }
  const nodes = value.nodes.map((item: unknown): FlowNode => {
    if (!record(item) || !identifier(item.id) || !version(item.contract) || !version(item.algorithm) || !parameters(item.params)) {
      throw new Error('Each step needs an ID, a versioned contract and algorithm, and a parameter object.');
    }
    return {
      id: item.id,
      contract: { id: item.contract.id, version: item.contract.version },
      algorithm: { id: item.algorithm.id, version: item.algorithm.version },
      params: structuredClone(item.params),
    };
  });
  const edges = value.edges.map((item: unknown) => {
    if (!record(item) || !endpoint(item.from) || !endpoint(item.to)) {
      throw new Error('Each connection needs source and destination step and port IDs.');
    }
    return { from: { node: item.from.node, port: item.from.port }, to: { node: item.to.node, port: item.to.port } };
  });
  return { schemaVersion: 1, id: value.id, nodes, edges };
}

/**
 * Check the endpoint contracts, port schemas and potential cycle for a proposed edge. A null result means
 * these checks passed. The editor replaces any existing edge into `to` and checks the resulting edge count.
 */
export function connectionIssue<Ports, A extends AlgorithmContract>(
  graph: FlowGraph, registry: ReadonlyMap<string, NodeContract<Ports, A>>, from: Endpoint, to: Endpoint,
): string | null {
  const contractOf = (nodeId: string) => {
    const node = graph.nodes.find(({ id }) => id === nodeId);
    const definition = node && registry.get(node.contract.id);
    return definition?.version === node?.contract.version ? definition : undefined;
  };
  const source = contractOf(from.node);
  const target = contractOf(to.node);
  const input = target && Object.hasOwn(target.inputs, to.port) ? target.inputs[to.port] : undefined;
  const incompatible = `${from.node}.${from.port} is incompatible with ${to.node}.${to.port}.`;
  if (!input || source?.output.port !== from.port) return incompatible;
  if (graph.nodes.length > flowLimits.nodes) return `A workflow needs 1 to ${flowLimits.nodes} steps.`;
  switch (proposeConnection(graph, from.node, to.node, source.output.schema, input.schema)) {
    case connectionCode.accepted: return null;
    case connectionCode.cycle: return `Connecting ${from.node}.${from.port} to ${to.node}.${to.port} forms a cycle.`;
    case connectionCode.rejected: return `A workflow can have at most ${flowLimits.edges} connections.`;
    default: return incompatible;
  }
}

/** Check a graph against node contracts. Compiling never runs an algorithm. */
export function compileFlow<Ports, A extends AlgorithmContract>(
  input: unknown, registry: ReadonlyMap<string, NodeContract<Ports, A>>,
): CompiledFlow<Ports, A> {
  const prepared = prepareFlow(input, registry);
  if (!prepared.ok) return prepared;
  const { session, ...plan } = prepared;
  return plan;
}

type PreparedFlow<Ports, A extends AlgorithmContract> =
  | Extract<CompiledFlow<Ports, A>, { ok: false }>
  | (Extract<CompiledFlow<Ports, A>, { ok: true }> & { session: ReturnType<typeof createSandboxSession> });

/** Bind host registrations, then retain the same compiled Sandbox instance for dispatch. */
export function prepareFlow<Ports, A extends AlgorithmContract>(
  input: unknown, registry: ReadonlyMap<string, NodeContract<Ports, A>>, concurrency = 1,
  streaming?: (algorithm: A) => StreamingPolicy,
): PreparedFlow<Ports, A> {
  let graph: FlowGraph;
  let session: ReturnType<typeof createSandboxSession>;
  try {
    graph = readFlowGraph(input);
    session = createSandboxSession(graph.nodes.map(({ id }) => id), concurrency);
  } catch (error) {
    return { ok: false, diagnostics: [error instanceof Error ? error.message : 'Invalid workflow.'] };
  }

  const diagnostics: string[] = [];
  const nodes = new Map<string, DraftNode<Ports, A>>();
  const seen = new Set<string>();
  for (const node of graph.nodes) {
    if (seen.has(node.id)) {
      diagnostics.push(`Duplicate step ID ${node.id}.`);
      continue;
    }
    seen.add(node.id);
    const definition = registry.get(node.contract.id);
    if (!definition || definition.version !== node.contract.version) {
      diagnostics.push(`${node.id}: unsupported contract ${node.contract.id}@${node.contract.version}.`);
      continue;
    }
    const algorithm = definition.algorithms.get(node.algorithm.id);
    if (!algorithm || algorithm.version !== node.algorithm.version) {
      diagnostics.push(`${node.id}: unsupported algorithm ${node.algorithm.id}@${node.algorithm.version}.`);
      continue;
    }
    try {
      const params = algorithm.settings(node.params);
      session.register(node.id, definition.output.schema, definition.inputs, streaming?.(algorithm));
      nodes.set(node.id, { node: { ...node, params }, definition, algorithm,
        producers: new Map(), rejectedInputs: new Set() });
    } catch (error) {
      diagnostics.push(`${node.id}: ${error instanceof Error ? error.message : 'invalid parameters'}`);
    }
  }

  // An input wired to a node that was already reported needs no second diagnostic of its own.
  for (const { from, to } of graph.edges) {
    const source = nodes.get(from.node);
    const target = nodes.get(to.node);
    if (!source || !target) {
      if (!seen.has(from.node) || !seen.has(to.node)) diagnostics.push(`Unknown endpoint in ${from.node} → ${to.node}.`);
      target?.rejectedInputs.add(to.port);
      continue;
    }
    const issue = source.definition.output.port === from.port
      ? session.connect(from.node, to.node, to.port) : connectionCode.incompatible;
    if (issue !== connectionCode.accepted) {
      if (issue === connectionCode.occupied) {
        diagnostics.push(`Multiple producers for ${to.node}.${to.port}.`);
      } else {
        diagnostics.push(`Incompatible ports ${from.node}.${from.port} → ${to.node}.${to.port}.`);
      }
      continue;
    }
    target.producers.set(to.port, from.node);
  }

  const order = diagnostics.length ? undefined : session.compile();
  if (!order) {
    // Translate a rejected graph into diagnostics with the original step and port names.
    for (const { node, definition, rejectedInputs } of nodes.values()) {
      for (const port of Object.keys(definition.inputs)) {
        if (session.missing(node.id, port) && !rejectedInputs.has(port)) {
          diagnostics.push(`Missing required input ${node.id}.${port}.`);
        }
      }
    }
    if (!diagnostics.length) {
      for (const group of session.cycles()) diagnostics.push(`Workflow connections form a cycle through ${group.join(', ')}.`);
    }
    return { ok: false, parsed: graph, diagnostics };
  }
  return {
    ok: true,
    parsed: graph,
    graph: { ...graph, nodes: graph.nodes.map(({ id }) => nodes.get(id)!.node) },
    order: order.map((id) => nodes.get(id)!),
    session,
  };
}
