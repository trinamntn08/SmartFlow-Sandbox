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
