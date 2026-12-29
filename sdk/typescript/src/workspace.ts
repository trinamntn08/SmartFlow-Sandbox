import type { FlowGraph } from './contracts.js';
import { readFlowGraph } from './validate-flow.js';
import { workspaceDefaults as defaults } from './workspace-defaults.js';
export { canvasMetrics, cardHeight, portOffset, freeSpot, zoomViewport, fitViewport } from './canvas.js';
export { historyLimit, workspaceHistory, type WorkspaceChange, type WorkspaceHistory } from './history.js';

export type Position = { readonly x: number; readonly y: number };
export type Viewport = Position & { readonly scale: number };
type Panel = typeof defaults.panels[number];
type LayoutGraph = { readonly nodes: readonly { readonly id: string }[] };

export interface Workspace<Graph extends LayoutGraph, ExtraPanel extends string = never> {
  readonly workspaceVersion: 1;
  readonly graph: Graph;
  readonly positions: Readonly<Record<string, Position>>;
  readonly viewport: Viewport;
  readonly panels: readonly (Panel | ExtraPanel)[];
  readonly column: number;
  readonly row: number;
  readonly selection: string | null;
}

export const initialViewport: Viewport = { x: defaults.viewX, y: defaults.viewY, scale: defaults.defaultZoom };
export const dividerBounds = {
  column: [defaults.minColumn, defaults.maxColumn],
  row: [defaults.minRow, defaults.maxRow],
} as const;

export function placeNode(index: number): Position {
  return {
    x: defaults.gridX + (index % defaults.columns) * defaults.spacingX,
    y: defaults.gridY + Math.floor(index / defaults.columns) * defaults.spacingY,
  };
}

function record(value: unknown): value is Record<string, unknown> {
  return !!value && typeof value === 'object' && !Array.isArray(value);
}

function bounded(value: number, min: number, max: number) {
  return Math.min(max, Math.max(min, value));
}

/** Restore the saved view, leaving graph validation and any host-specific migration to readGraph. */
export function normalizeWorkspace<Graph extends LayoutGraph, ExtraPanel extends string = never>(
  input: unknown,
  options: {
    readonly readGraph: (value: unknown) => Graph;
    readonly source?: 'file' | 'autosave';
    readonly defaultSelection?: (graph: Graph) => string | null;
    readonly extraPanels?: readonly ExtraPanel[];
  },
): Workspace<Graph, ExtraPanel> {
  const saved = record(input) && 'workspaceVersion' in input;
  if (saved && input.workspaceVersion !== 1) throw new Error('Unsupported SmartFlow workspace version.');
  const graph = options.readGraph(saved ? input.graph : input);
  const value = (saved ? input : {}) as Partial<Workspace<Graph, ExtraPanel>>;
  const coordinate = (n: number, limit: number) => options.source === 'autosave' ? n : bounded(n, -limit, limit);
  const positions = Object.fromEntries(graph.nodes.map(({ id }, index) => {
    const position = value.positions && Object.hasOwn(value.positions, id) ? value.positions[id] : undefined;
    const point = position && Number.isFinite(position.x) && Number.isFinite(position.y)
      ? { x: coordinate(position.x, defaults.positionLimit), y: coordinate(position.y, defaults.positionLimit) }
      : placeNode(index);
    return [id, { ...(record(position) ? position : {}), ...point }];
  }));
  const view = value.viewport;
  const viewport = view && Number.isFinite(view.x) && Number.isFinite(view.y) && Number.isFinite(view.scale)
    ? { ...view, x: coordinate(view.x, defaults.viewportLimit), y: coordinate(view.y, defaults.viewportLimit),
      scale: bounded(view.scale, defaults.minZoom, defaults.maxZoom) }
    : { ...(record(view) ? view : {}), ...initialViewport };
  const allowed = new Set<string>([...defaults.panels, ...(options.extraPanels ?? [])]);
  const panels = Array.isArray(value.panels) && value.panels.length > 0 && new Set(value.panels).size === value.panels.length
    && value.panels.every(panel => allowed.has(panel)) ? value.panels : defaults.panels;
  const selection = value.selection === null || (typeof value.selection === 'string' && Object.hasOwn(positions, value.selection))
    ? value.selection : options.defaultSelection ? options.defaultSelection(graph) : graph.nodes[0]?.id ?? null;
  return {
    // Only the workspace envelope contributes extension fields. The normalized values always win.
    ...value, workspaceVersion: 1, graph, positions, viewport, panels: [...panels], selection,
    column: typeof value.column === 'number' && Number.isFinite(value.column)
      ? bounded(value.column, ...dividerBounds.column) : defaults.defaultColumn,
    row: typeof value.row === 'number' && Number.isFinite(value.row)
      ? bounded(value.row, ...dividerBounds.row) : defaults.defaultRow,
  };
}

export function isSandboxWorkspace(input: unknown) {
  return record(input) && 'workspaceVersion' in input && record(input.graph) && input.graph.schemaVersion === 2;
}

/** Export the portable runner's graph as a standalone schema 2 document. */
export function toSandboxGraph(graph: FlowGraph) {
  return {
    schemaVersion: 2 as const, id: graph.id, edges: graph.edges,
    nodes: graph.nodes.map(({ contract, ...node }) => ({ ...node, stepType: contract })),
  };
}

/** Project a standalone schema 2 document onto the runner's v1 fields. Keep the original for lossless editing. */
export function fromSandboxGraph(input: unknown): FlowGraph {
  if (!record(input) || input.schemaVersion !== 2) throw new Error('Choose a graph with schema version 2.');
  if (input.components !== undefined && (!Array.isArray(input.components) || input.components.length)) {
    throw new Error('Expand Sandbox components into individual steps before exporting the graph.');
  }
  if (!Array.isArray(input.nodes)) throw new Error('The Sandbox graph needs a list of steps.');
  const nodes = input.nodes.map((node) => {
    if (!record(node) || !record(node.stepType)) throw new Error('Each Sandbox step needs a stepType reference.');
    if (node.stepType.id === 'smartflow.component' || 'component' in node) {
      throw new Error('Expand Sandbox components into individual steps before exporting the graph.');
    }
    return { ...node, contract: node.stepType };
  });
  return readFlowGraph({ ...input, schemaVersion: 1, nodes });
}
