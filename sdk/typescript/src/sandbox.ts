import { sandboxBase64, sandboxRevision } from './sandbox-binary.js';
import type { FlowGraph } from './contracts.js';
import type { PortSpecs } from './registry.js';

/** Sandbox ABI v1. Only handles, schema numbers and state codes cross the WebAssembly boundary. */
interface Coordinator extends WebAssembly.Exports {
  sf_version(): number;
  sf_max_nodes(): number;
  sf_max_edges(): number;
  sf_max_inputs(): number;
  sf_init(count: number, concurrency: number): number;
  sf_node(index: number, lightweight: number): number;
  sf_output(index: number, schema: number): number;
  sf_input(index: number, port: number, schema: number, optional: number): number;
  sf_edge(from: number, to: number, optional: number, stream: number): number;
  sf_propose(from: number, to: number, outputSchema: number, inputSchema: number): number;
  sf_connect_checked(from: number, to: number, port: number, stream: number): number;
  sf_missing(index: number, port: number): number;
  sf_cycle_group(index: number): number;
  sf_compile(): number;
  sf_order(rank: number): number;
  sf_ready(index: number): number;
  sf_next(): number;
  sf_progress(index: number): number;
  sf_partial(index: number): number;
  sf_finish(index: number, outcome: number): number;
  sf_cancel(): number;
}

const outcomeCode = {
  ok: 0, 'execution-error': 1, 'insufficient-evidence': 2, 'unsupported-input': 2, blocked: 3,
} as const;

export const connectionCode = { accepted: 0, incompatible: 1, occupied: 2, cycle: 3, rejected: 4 } as const;

const module = new WebAssembly.Module(Uint8Array.from(atob(sandboxBase64), (char) => char.charCodeAt(0)));

function readLimits() {
  const engine = new WebAssembly.Instance(module).exports as Coordinator;
  if (engine.sf_version() !== 1 || !engine.sf_max_nodes) {
    throw new Error(`Incompatible SmartFlow Sandbox ${sandboxRevision}. Use the matching SDK and Wasm module.`);
  }
  return Object.freeze({ nodes: engine.sf_max_nodes(), edges: engine.sf_max_edges(), inputs: engine.sf_max_inputs() });
}

export const portableLimits = readLimits();

export interface StreamingPolicy {
  readonly lightweight?: boolean;
  readonly streamInput?: string;
}

function coordinator(ids: readonly string[], concurrency: number) {
  const engine = new WebAssembly.Instance(module).exports as Coordinator;
  if (engine.sf_version() !== 1 || !engine.sf_init(ids.length, concurrency)) {
    throw new Error(`Cannot initialize SmartFlow Sandbox ${sandboxRevision} with ABI v1.`);
  }

  const indices = new Map(ids.map((id, index) => [id, index]));
  const schemas = new Map<string, number>();
  function schema(name: string) {
    if (!schemas.has(name)) schemas.set(name, schemas.size + 1);
    return schemas.get(name)!;
  }

  return { engine, indices, schema };
}

// An editor asks about every visible target on each drag update. Reuse only the last draft's topology,
// never a run or an editor object. Recheck the supplied port schemas even if the topology is unchanged.
let draft: (ReturnType<typeof coordinator> & { topology: string }) | undefined;

export function proposeConnection(graph: FlowGraph, from: string, to: string, output: string, input: string) {
  const ids = graph.nodes.map(({ id }) => id);
  const edges = graph.edges.map(({ from, to }) => [from.node, to.node]);
  const topology = JSON.stringify([ids, edges]);
  if (draft?.topology !== topology) {
    const candidate = coordinator(ids, 1);
    for (const [source, target] of edges) {
      const start = candidate.indices.get(source);
      const end = candidate.indices.get(target);
      if (start !== undefined && end !== undefined && !candidate.engine.sf_edge(start, end, 0, 0)) {
        return connectionCode.rejected;
      }
    }
    draft = { ...candidate, topology };
  }
  const { engine, indices, schema } = draft;
  return engine.sf_propose(indices.get(from) ?? -1, indices.get(to) ?? -1, schema(output), schema(input));
}

/** Each compiled workflow owns one coordinator, even when another run supersedes it. */
export function createSandboxSession(ids: readonly string[], concurrency: number) {
  const { engine, indices, schema } = coordinator(ids, concurrency);
  const ports = new Map<string, Map<string, { index: number; stream: boolean }>>();
  return {
    register<Ports>(id: string, output: string, inputs: PortSpecs<Ports>, policy: StreamingPolicy = {}) {
      const index = indices.get(id)!;
      if (!engine.sf_node(index, Number(!!policy.lightweight)) || !engine.sf_output(index, schema(output))) {
        throw new Error(`Cannot register step ${id}.`);
      }
      const declarations = new Map<string, { index: number; stream: boolean }>();
      for (const [name, spec] of Object.entries(inputs)) {
        const port = declarations.size;
        if (!engine.sf_input(index, port, schema(spec.schema), Number(!!spec.optional))) {
          throw new Error(`A Sandbox workflow supports at most ${portableLimits.inputs} declared inputs.`);
        }
        declarations.set(name, { index: port, stream: !spec.optional && policy.streamInput === name });
      }
      ports.set(id, declarations);
    },
    connect(from: string, to: string, port: string) {
      const input = ports.get(to)?.get(port);
      if (!input) return connectionCode.incompatible;
      return engine.sf_connect_checked(indices.get(from)!, indices.get(to)!, input.index, Number(input.stream));
    },
    missing(id: string, port: string) {
      const input = ports.get(id)?.get(port);
      return !!input && !!engine.sf_missing(indices.get(id)!, input.index);
    },
    cycles() {
      const groups = new Map<number, string[]>();
      ids.forEach((id, index) => {
        const group = engine.sf_cycle_group(index);
        if (group < 0) return;
        if (!groups.has(group)) groups.set(group, []);
        groups.get(group)!.push(id);
      });
      return [...groups.values()];
    },
    compile() {
      if (!engine.sf_compile()) return undefined;
      return ids.map((_, rank) => ids[engine.sf_order(rank)]);
    },
    ready: (id: string) => !!engine.sf_ready(indices.get(id)!),
    next: (): string | undefined => ids[engine.sf_next()],
    progress: (id: string) => !!engine.sf_progress(indices.get(id)!),
    partial: (id: string) => !!engine.sf_partial(indices.get(id)!),
    finish(id: string, outcome: keyof typeof outcomeCode) {
      if (!engine.sf_finish(indices.get(id)!, outcomeCode[outcome])) {
        throw new Error(`Sandbox rejected the result of step ${id}.`);
      }
    },
    cancel: () => engine.sf_cancel(),
  };
}
