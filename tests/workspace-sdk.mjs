// node tests/workspace-sdk.mjs <compiled workspace.js>
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

const { normalizeWorkspace, fromSandboxGraph, toSandboxGraph } = await import(pathToFileURL(process.argv[2]));
assert.equal(typeof normalizeWorkspace, 'function', 'The SDK must support workspace layouts without an app registry.');
const { input, expected } = JSON.parse(readFileSync(new URL('./fixtures/workspace-normalization.json', import.meta.url)));
const readGraph = value => value;
const original = structuredClone(input);
assert.deepEqual(normalizeWorkspace(input, { readGraph }), expected);
assert.deepEqual(input, original);
const graph = { ...input.graph, hostMetadata: 'keep' };
const id = graph.nodes[0].id;
const saved = { workspaceVersion: 1, graph, hostMetadata: { title: 'Inspection' },
  positions: { [id]: { x: 50000, y: 1, color: 'blue' } },
  panels: ['host'], viewport: { x: 1, y: 2, scale: 1, grid: false }, selection: null };
const local = normalizeWorkspace(saved, { readGraph, source: 'autosave', extraPanels: ['host'] });
assert.deepEqual(local.positions[id], saved.positions[id]);
assert.deepEqual(local.viewport, saved.viewport);
assert.deepEqual(local.graph, graph);
assert.deepEqual(local.hostMetadata, saved.hostMetadata);
assert.equal(Object.hasOwn(normalizeWorkspace(graph, { readGraph }), 'hostMetadata'), false);
assert.deepEqual(normalizeWorkspace(local, { readGraph, source: 'autosave', extraPanels: ['host'] }), local);
const duplicate = { ...saved, panels: ['viewer', 'viewer'] };
const normalized = normalizeWorkspace(duplicate, { readGraph });
assert.deepEqual(normalized.hostMetadata, saved.hostMetadata);
assert.deepEqual(normalized.panels, ['graph', 'viewer', 'gantt', 'inspector']);
assert.deepEqual(normalizeWorkspace(normalized, { readGraph }), normalized);
normalized.panels.pop();
assert.deepEqual(normalizeWorkspace(duplicate, { readGraph }).panels, ['graph', 'viewer', 'gantt', 'inspector']);
assert.deepEqual(duplicate.panels, ['viewer', 'viewer']);
assert.deepEqual(local.panels, ['host']);
assert.equal(local.selection, null);
assert.deepEqual(normalizeWorkspace(saved, { readGraph }).panels, ['graph', 'viewer', 'gantt', 'inspector']);
assert.throws(() => normalizeWorkspace({ ...saved, workspaceVersion: 2 }, { readGraph }), /workspace version/i);

// Only the explicit runner adapter converts the schema 2 document to a schema 1 graph.
const runnerGraph = fromSandboxGraph(input.graph);
assert.equal(runnerGraph.schemaVersion, 1);
assert.deepEqual(toSandboxGraph(runnerGraph), input.graph);
assert.throws(() => fromSandboxGraph(runnerGraph), /schema version 2/i);
assert.throws(() => fromSandboxGraph({ ...input.graph, components: [{}] }), /components/i);

// Workspace operations are usable without a browser, widget or application registry.
const { freeSpot, cardHeight, portOffset, zoomViewport, fitViewport, workspaceHistory, historyLimit, canvasMetrics }
  = await import(pathToFileURL(process.argv[2]));
assert.equal(typeof freeSpot, 'function', 'SDK must own card placement');
assert.equal(cardHeight(10), 268);
assert.equal(cardHeight(0), 79);
assert.deepEqual(portOffset(1, true), { x: 188, y: 79.5 });
const origin = { x: 16, y: 20 };
const tall = { ...origin, height: cardHeight(10) };
assert.deepEqual(freeSpot([tall], origin, cardHeight(1)), { x: 16, y: 332 });
assert.deepEqual(freeSpot([{ ...tall, x: 214 }], origin, cardHeight(1)), { x: 16, y: 176 });
assert.deepEqual(freeSpot([{ ...tall, y: 400 }], origin, cardHeight(10)), { x: 16, y: 800 });
assert.deepEqual(zoomViewport({ x: 10, y: 5, scale: 1 }, { x: 20, y: 15 }, 3), { x: 0, y: -5, scale: 2 });
assert.deepEqual(fitViewport({ x: 10, y: 15, width: 100, height: 50 }, { width: 142, height: 92 }),
  { x: 11, y: 6, scale: 1 });
assert.equal(canvasMetrics.minZoom, .25);
const { openHistory, changeWorkspace } = workspaceHistory();
const start = openHistory(local);
let history = start;
for (let i = 0; i <= historyLimit; i++) {
  history = changeWorkspace(history, { type: 'edit', layout: { graph: { ...graph, id: String(i) }, positions: local.positions } });
}
assert.equal(history.past.length, 100);
assert.equal(history.past[0].graph.id, '0');
assert.equal(start.past.length, 0);
history = changeWorkspace(history, { type: 'update', update: w => ({ ...w, column: 32 }) });
const previous = changeWorkspace(history, { type: 'undo' });
assert.equal(previous.workspace.graph.id, '99');
assert.equal(previous.workspace.column, 32);
assert.deepEqual(changeWorkspace(previous, { type: 'redo' }), history);
assert.equal(changeWorkspace(previous, { type: 'load', workspace: local, keepPanels: true }).future.length, 0);
