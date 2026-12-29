// node tests/typescript.mjs <built-sdk/index.js>
import assert from 'node:assert/strict';
import { pathToFileURL } from 'node:url';

const sdk = await import(pathToFileURL(process.argv[2]).href);
assert.deepEqual(sdk.portableLimits, { nodes: 64, edges: 256, inputs: 1024 });
const define = sdk.createNodeFactory();
const output = { port: 'value', schema: 'number@1' };
const read = define({
  id: 'read', version: 1, inputs: {}, output,
  algorithms: { run: { version: 1, settings: sdk.noSettings,
    run: (_, __, context) => ({ status: 'ok', value: context.initial }) } },
});
const double = define({
  id: 'double', version: 1, inputs: { input: { schema: output.schema } }, output,
  algorithms: { run: { version: 1, settings: sdk.noSettings,
    run: ({ input }) => ({ status: 'ok', value: 2 * input }) } },
});
const registry = new Map([[read.id, read], [double.id, double]]);
const wire = (source, target) => ({ from: { node: source, port: 'value' }, to: { node: target, port: 'input' } });
const graph = {
  id: 'arithmetic', schemaVersion: 1,
  nodes: [read, double].map(({ id, version }) => ({ id, contract: { id, version }, algorithm: { id: 'run', version }, params: {} })),
  edges: [wire('read', 'double')],
};
const draft = { ...graph, edges: [] };
const { from, to } = graph.edges[0];
assert.equal(sdk.connectionIssue(draft, registry, from, to), null);
assert.equal(sdk.connectionIssue(graph, registry, from, to), null);
assert.equal(sdk.connectionIssue(graph, registry, wire('double', 'double').from, to),
  'Connecting double.value to double.input forms a cycle.');
// A host may mutate a draft between hover events. Reevaluate topology and schemas independently.
const editing = { ...graph, nodes: [...graph.nodes, { ...graph.nodes[1], id: 'again' }], edges: [wire('double', 'again')] };
const proposed = wire('again', 'double');
const preview = () => sdk.connectionIssue(editing, registry, proposed.from, proposed.to);
assert.match(preview(), /cycle/);
editing.edges[0].from.node = 'read';
assert.equal(preview(), null);
registry.set('double', { ...double, output: { ...output, schema: 'text@1' } });
assert.match(preview(), /incompatible/);
registry.set('double', double);
assert.deepEqual(sdk.compileFlow(draft, registry).diagnostics, ['Missing required input double.input.']);
assert.deepEqual(sdk.compileFlow({ ...graph, edges: [...graph.edges, ...graph.edges] }, registry).diagnostics,
  ['Multiple producers for double.input.']);
assert.deepEqual(sdk.compileFlow({ ...graph, edges: [wire('double', 'double')] }, registry).diagnostics,
  ['Workflow connections form a cycle through double.']);
const runner = sdk.createFlowRunner(registry, { source: 'example', initial: 21 }, {}, { inspection: true });
try {
  const result = await runner.run(graph, () => {});
  assert.equal(result.phase, 'complete');
  assert.deepEqual(result.artifacts.find(step => step.nodeId === 'double').outcome, { status: 'ok', value: 42 });
} finally {
  runner.dispose();
}

// A synchronous preview is a fallback until the operation publishes its own stream.
for (const mode of ['complete', 'fail', 'cancel', 'replace']) {
  const consumed = Promise.withResolvers();
  const finish = Promise.withResolvers();
  let calls = 0;
  const source = define({
    id: 'read', version: 1, inputs: {}, output,
    algorithms: { run: { version: 1, settings: sdk.noSettings, async run(_, __, { publishPartial, signal }) {
      if (++calls > 1) return { status: 'ok', value: 5 };
      publishPartial(2);
      if (mode === 'cancel') signal.addEventListener('abort', () => finish.reject(signal.reason), { once: true });
      const outcome = await finish.promise;
      if (mode === 'replace') publishPartial(99);
      return outcome;
    } } },
  });
  const consumer = define({
    id: 'double', version: 1, inputs: { input: { schema: output.schema } }, output,
    algorithms: { run: { version: 1, settings: sdk.noSettings, streamInput: 'input', preview: () => -1,
      async run({ input }, _, { publishPartial, inputUpdates }) {
        if (inputUpdates) {
          for await (const current of inputUpdates('input')) {
            input = current;
            publishPartial(2 * input);
            consumed.resolve();
          }
        }
        return { status: 'ok', value: 2 * input };
      } } },
  });
  const steps = new Map([[source.id, source], [consumer.id, consumer]]);
  const stream = sdk.createFlowRunner(steps, { source: mode }, {}, { streaming: true, inspection: true });
  const snapshots = [];
  const value = state => state.artifacts.find(step => step.nodeId === 'double')?.outcome.value;
  const first = stream.run(graph, state => snapshots.push(state));
  await consumed.promise;
  assert.ok(snapshots.some(state => value(state) === -1));
  assert.equal(value(snapshots.at(-1)), 4, 'Published partial supersedes the earlier preview');
  if (mode === 'complete') {
    finish.resolve({ status: 'ok', value: 3 });
    assert.equal(value(await first), 6);
    const cached = await stream.run(graph, () => {});
    assert.deepEqual(cached.nodes.map(node => node.status), ['reused', 'reused']);
    assert.equal(value(cached), 6);
    assert.equal(calls, 1);
  } else if (mode === 'fail') {
    finish.resolve({ status: 'execution-error', reason: 'Source failed' });
    assert.deepEqual((await first).nodes.map(node => node.status), ['failed', 'blocked']);
    for (const state of snapshots.filter(state => state.nodes[0].status === 'failed')) {
      assert.equal(value(state), undefined, 'Retract both the preview and the stream before reporting failure');
    }
  } else if (mode === 'cancel') {
    await stream.cancel();
    assert.equal((await first).phase, 'cancelled');
    assert.deepEqual((await first).artifacts, []);
  } else {
    const before = snapshots.length;
    const replacement = await stream.run(graph, () => {});
    finish.resolve({ status: 'ok', value: 99 });
    assert.equal((await first).phase, 'cancelled');
    assert.equal(snapshots.length, before, 'Late updates from a superseded run must be ignored');
    assert.equal(value(replacement), 10);
  }
  stream.dispose();
}
