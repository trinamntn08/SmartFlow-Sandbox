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
const edits = ['addFlowNode', 'replaceFlowNode', 'removeFlowNode', 'disconnectFlowInput', 'connectFlowInput', 'sameEndpoint'];
assert.deepEqual([...edits, 'invokeOperation'].filter(name => typeof sdk[name] !== 'function'), []);

// Drafts may be incomplete or contain duplicate IDs. Keep all untouched data, including host extensions.
const template = { contract: { id: 'double', version: 1 }, algorithm: { id: 'run', version: 1 }, params: {} };
const first = sdk.addFlowNode(graph, template);
assert.equal(first.node.id, 'double-2');
const extra = sdk.addFlowNode(first.graph, { ...template, contract: { id: 'numeric.scale', version: 1 } });
assert.equal(extra.node.id, 'numeric-scale');
const long = { ...template, contract: { id: 'x'.repeat(80), version: 1 } };
const collision = sdk.addFlowNode(sdk.addFlowNode(graph, long).graph, long);
assert.equal(sdk.readFlowGraph(collision.graph).nodes.at(-1).id, 'x'.repeat(78) + '-2');
assert.equal(sdk.addFlowNode({ ...graph, nodes: Array(64).fill(graph.nodes[0]) }, template), undefined);
const duplicate = { ...graph, tag: 'host', nodes: [...graph.nodes, { ...graph.nodes[1], color: 'blue' }] };
const changed = sdk.replaceFlowNode(duplicate, 2, { ...graph.nodes[1], params: { count: 3 } });
assert.equal(changed.tag, 'host');
assert.equal(changed.nodes[2].color, 'blue');
assert.equal(changed.nodes[2].params.count, 3);
assert.equal(changed.nodes[1], graph.nodes[1]);
assert.deepEqual(sdk.removeFlowNode(changed, 2), { ...graph, tag: 'host' });
const one = sdk.removeFlowNode(duplicate, 'double');
assert.deepEqual(one.nodes, [graph.nodes[0]]);
assert.deepEqual(one.edges, []);
assert.equal(sdk.removeFlowNode(one, 0), one);
assert.deepEqual(sdk.disconnectFlowInput(graph, to), draft);
assert.equal(sdk.disconnectFlowInput(draft, to), draft);
const validate = (candidate, start, end) => sdk.connectionIssue(candidate, registry, start, end);
assert.equal(sdk.connectFlowInput(graph, from, to, validate).graph, graph);
const invalid = sdk.connectFlowInput(graph, { ...from, port: 'bad' }, to, validate);
assert.equal(invalid.graph, graph);
assert.match(invalid.issue, /incompatible/);
const moved = wire('double', 'double-2');
const original = { ...first.graph, edges: [
  { color: 'blue', from: { ...from, channel: 1 }, to: { ...to, channel: 2 } },
  { color: 'green', from: { ...moved.from, channel: 3 }, to: { ...moved.to, channel: 4 } },
] };
const before = structuredClone(original);
const reverse = wire('double-2', 'double');
assert.match(sdk.connectFlowInput(original, reverse.from, reverse.to, validate).issue, /cycle/);
// The old wire must be removed before validating the reverse direction.
const reversed = sdk.connectFlowInput(original, reverse.from, reverse.to, validate, moved.to);
assert.equal(reversed.issue, null);
assert.deepEqual(reversed.graph.edges, [{ from: reverse.from, to: original.edges[0].to }]);
const rerouted = sdk.connectFlowInput(original, from, moved.to, validate, to);
assert.deepEqual(rerouted.graph.edges, [{ from: original.edges[0].from, to: original.edges[1].to }]);
const unchanged = sdk.connectFlowInput(original, from, to, validate);
assert.equal(unchanged.graph, original);
const duplicates = { ...original, edges: [...original.edges, graph.edges[0]] };
assert.deepEqual(sdk.connectFlowInput(duplicates, from, to, validate).graph, original);
assert.deepEqual(original, before);
const full = { ...first.graph, edges: Array(256).fill(graph.edges[0]) };
assert.match(sdk.connectFlowInput(full, moved.from, moved.to, validate).issue, /256 connections/);
assert.deepEqual(sdk.connectFlowInput(full, from, to, validate).graph.edges, [graph.edges[0]]);

// A host with its own scheduler can invoke one registered operation using the compiler's settings rules.
const settings = sdk.numberSettings({ factor: { defaultValue: 3, min: 1, max: 5, integer: true } });
const multiply = define({
  id: 'multiply', version: 1, inputs: { input: { schema: output.schema }, extra: { schema: output.schema, optional: true } },
  output, algorithms: { run: { version: 1, settings, run(inputs, params, context) {
    assert.equal(Object.hasOwn(inputs, 'unknown'), false);
    context.onProgress(1, 1);
    return { status: 'ok', value: inputs.input * params.factor + (inputs.extra ?? 0) };
  } } },
});
const operations = new Map([[multiply.id, multiply]]);
const request = { ...template, contract: { id: 'multiply', version: 1 }, inputs: { input: 7, unknown: 9 } };
const progress = [];
const context = { signal: new AbortController().signal, onProgress: (...args) => progress.push(args) };
const invoke = (change, check) => sdk.invokeOperation(operations, { ...request, ...change }, context, check);
assert.deepEqual(await invoke({}), { status: 'ok', value: 21 });
assert.deepEqual(progress, [[1, 1]]);
assert.equal((await invoke({ inputs: { input: 7, extra: 2 }, params: { factor: 5 } })).value, 37);
await assert.rejects(invoke({ contract: { ...request.contract, version: 9 } }), /Unsupported contract multiply@9/);
await assert.rejects(invoke({ algorithm: { id: 'run', version: 9 } }), /Unsupported algorithm run@9/);
await assert.rejects(invoke({ inputs: Object.create({ input: 7 }) }), /Missing required input input/);
await assert.rejects(invoke({ inputs: { input: null } }), /Missing required input input/);
await assert.rejects(invoke({ params: { factor: 3.5 } }), /integer/);
await assert.rejects(invoke({}, (schema, value, port) => { throw new Error([schema, value, port].join()); }),
  /number@1,7,input/);
assert.equal(progress.length, 2);
await assert.rejects(invoke({}, async () => { throw new Error('Rejected by host'); }), /Rejected by host/);
const checking = new AbortController();
await assert.rejects(sdk.invokeOperation(operations, request, { ...context, signal: checking.signal },
  async () => { checking.abort(new Error('Stopped while checking')); }), /Stopped while checking/);
assert.equal(progress.length, 2, 'Never dispatch after failed or cancelled validation');

// Two invocations can use the same frozen host. Keep private field access and separate progress lifetimes.
class Reader {
  #value = 42;
  #updates = [];
  signal = new AbortController().signal;
  read() { return this.#value; }
  listener() { this.#updates.push(this.#value); }
  get updates() { return this.#updates; }
  onProgress(done) { this.#updates.push(done); }
}
const reader = Object.freeze(new Reader());
const callbacks = [];
const release = Promise.withResolvers();
const single = define({
  id: 'read', version: 1, inputs: {}, output,
  algorithms: { run: { version: 1, settings: sdk.noSettings, async run(_, __, call) {
    callbacks.push(call.onProgress);
    if (callbacks.length === 1) await release.promise;
    const value = call.read();
    assert.equal(call.updates, reader.updates);
    return { status: 'ok', value };
  } } },
});
const readOnce = () => sdk.invokeOperation(new Map([[single.id, single]]), { ...graph.nodes[0], inputs: {} }, reader);
const waiting = readOnce();
assert.equal((await readOnce()).value, 42);
callbacks[0](1, 2);
callbacks[1](2, 2);
release.resolve();
assert.equal((await waiting).value, 42);
callbacks[0](3, 3);
assert.deepEqual(reader.updates, [1]);

// Listener removal must match the function registered previously, even across calls on one host.
const events = new EventTarget();
const subscription = define({
  id: 'read', version: 1, inputs: {}, output,
  algorithms: { run: { version: 1, settings: sdk.noSettings, run(_, __, call) {
    events.addEventListener('temporary', call.listener);
    events.removeEventListener('temporary', call.listener);
    events.dispatchEvent(new Event('temporary'));
    assert.deepEqual(call.updates, [1], 'A removed listener must not run');
    assert.equal(call.constructor, Reader);
    return { status: 'ok', value: call.listener };
  } } },
});
const listener = async host => (await sdk.invokeOperation(new Map([[subscription.id, subscription]]),
  { ...graph.nodes[0], inputs: {} }, host)).value;
const registered = await listener(reader);
const otherReader = new Reader();
otherReader.onProgress(1);
assert.notEqual(await listener(otherReader), registered);
events.addEventListener('sample', registered);
events.removeEventListener('sample', await listener(reader));
events.dispatchEvent(new Event('sample'));
assert.deepEqual(reader.updates, [1]);
registered();
assert.deepEqual(reader.updates, [1, 42]);

// A worker may ignore its signal or retain the progress callback after returning.
for (const cancel of [true, false]) {
  const controller = new AbortController();
  const started = Promise.withResolvers();
  const resume = Promise.withResolvers();
  const host = Object.freeze({ source: 'recording', frames: [1, 2], signal: controller.signal, listener: () => {},
    updates: [], onProgress(done) { this.updates.push(done); } });
  const delayed = define({
    id: 'multiply', version: 1, inputs: {}, output,
    algorithms: { run: { version: 1, settings, async run(_, __, call) {
      const copy = { ...call };
      started.resolve(copy.onProgress);
      assert.equal(copy.source, host.source);
      assert.equal(copy.frames, host.frames);
      assert.equal(copy.listener, host.listener);
      assert.equal(copy.signal, host.signal);
      copy.onProgress(1, 3);
      await resume.promise;
      call.onProgress(2, 3);
      return { status: 'ok', value: 42 };
    } } },
  });
  const pending = sdk.invokeOperation(new Map([[delayed.id, delayed]]), request, host);
  const lateProgress = await started.promise;
  assert.deepEqual(host.updates, [1]);
  if (cancel) controller.abort(new Error('Stopped while running'));
  resume.resolve();
  if (cancel) await assert.rejects(pending, /Stopped while running/);
  else assert.deepEqual(await pending, { status: 'ok', value: 42 });
  lateProgress(3, 3);
  assert.deepEqual(host.updates, cancel ? [1] : [1, 2]);
}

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
