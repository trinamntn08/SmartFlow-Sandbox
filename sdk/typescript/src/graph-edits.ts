import type { Endpoint, FlowGraph, FlowNode } from './contracts.js';
import { flowLimits, identifierLimit } from './validate-flow.js';

export function sameEndpoint(a: Endpoint, b: Endpoint) {
  return a.node === b.node && a.port === b.port;
}

/** Allocate a readable ID, allowing room for a suffix even on a maximum-length contract ID. */
export function addFlowNode(graph: FlowGraph, template: Omit<FlowNode, 'id'>) {
  if (graph.nodes.length >= flowLimits.nodes) return undefined;
  const base = template.contract.id.replaceAll('.', '-');
  const used = new Set(graph.nodes.map(node => node.id));
  let id = base;
  for (let counter = 2; used.has(id); counter++) {
    const suffix = `-${counter}`;
    id = base.slice(0, identifierLimit - suffix.length) + suffix;
  }
  const node = { ...template, id };
  return { graph: { ...graph, nodes: [...graph.nodes, node] }, node };
}

// An index identifies one occurrence in a malformed draft. An ID selects every matching occurrence.
function matches(node: FlowNode, index: number, target: string | number) {
  return typeof target === 'number' ? index === target : node.id === target;
}

/** Update settings or implementation while keeping the node's identity and wiring. */
export function replaceFlowNode(graph: FlowGraph, target: string | number, replacement: FlowNode): FlowGraph {
  const nodes = graph.nodes.map((node, index) => matches(node, index, target) && node !== replacement
    ? { ...node, ...replacement, id: node.id } : node);
  return nodes.some((node, index) => node !== graph.nodes[index]) ? { ...graph, nodes } : graph;
}

export function removeFlowNode(graph: FlowGraph, target: string | number): FlowGraph {
  const nodes = graph.nodes.filter((node, index) => !matches(node, index, target));
  if (!nodes.length || nodes.length === graph.nodes.length) return graph;
  const id = typeof target === 'string' ? target : graph.nodes[target].id;
  const edges = nodes.some(node => node.id === id) ? graph.edges
    : graph.edges.filter(({ from, to }) => from.node !== id && to.node !== id);
  return { ...graph, nodes, edges };
}

export function disconnectFlowInput(graph: FlowGraph, to: Endpoint): FlowGraph {
  const edges = graph.edges.filter(edge => !sameEndpoint(edge.to, to));
  return edges.length === graph.edges.length ? graph : { ...graph, edges };
}

/** Validate after detaching both the original and the displaced wire. Rejection leaves the draft untouched. */
export function connectFlowInput(
  graph: FlowGraph, from: Endpoint, to: Endpoint,
  validate: (draft: FlowGraph, from: Endpoint, to: Endpoint) => string | null, previous?: Endpoint,
): { graph: FlowGraph; issue: string | null } {
  type Edge = FlowGraph['edges'][number];
  const edges: Edge[] = [];
  let retained: Edge | undefined;
  let position = -1;
  let source = from;
  let destination: Endpoint | undefined;
  for (const edge of graph.edges) {
    const target = sameEndpoint(edge.to, to);
    const moved = previous && sameEndpoint(edge.to, previous);
    if (!target && !moved) {
      edges.push(edge);
      continue;
    }
    if (target) destination ??= edge.to;
    if (!sameEndpoint(edge.from, from)) continue;
    if (moved) source = edge.from;
    if (target && !retained) {
      retained = edge;
      position = edges.length;
    }
  }
  if (retained && edges.length === graph.edges.length - 1) return { graph, issue: null };
  if (edges.length >= flowLimits.edges) {
    return { graph, issue: `A workflow supports up to ${flowLimits.edges} connections.` };
  }
  const issue = validate({ ...graph, edges }, from, to);
  if (issue) return { graph, issue };
  // Match native connectPorts: only an identical wire keeps its metadata and position.
  if (retained) edges.splice(position, 0, retained);
  else edges.push({ from: source, to: destination ?? to });
  return { graph: { ...graph, edges }, issue: null };
}
