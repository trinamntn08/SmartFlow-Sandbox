// Run in a browser module or with node tests/portable.mjs <module.wasm>.
export async function proof(bytes) {
  const module = await WebAssembly.compile(bytes);
  const check = (v, message) => { if (!v) throw new Error(message); };
  const make = (n, concurrency) => {
    const run = new WebAssembly.Instance(module).exports;
    check(run.sf_version() === 1 && run.sf_init(n, concurrency), 'ABI or initialisation');
    return run;
  };
  const traces = [];
  let previous;
  for (const stop of [false, true, false]) {
    const run = make(2, 1);
    check(run.sf_edge(0, 1, 0, 1) && run.sf_compile(), 'stream');
    check(run.sf_next() === 0 && run.sf_next() === -1, 'Count starts alone');
    const trace = [];
    for (const count of [1, 2, 3]) {
      await new Promise(resolve => setTimeout(resolve, 10));
      if (previous) check(!previous.sf_partial(0), 'stale update');
      check(run.sf_progress(0) && run.sf_partial(0), 'Count update');
      if (count === 1) check(run.sf_next() === 1, 'Double starts');
      check(run.sf_state(0) === 1 && run.sf_partial(1), 'early Double');
      trace.push(count * 2);
      if (stop) {
        check(run.sf_cancel() && !run.sf_partial(1) && !run.sf_finish(0, 0)
          && run.sf_state(1) === 6, 'stop');
        previous = run;
        break;
      }
    }
    if (!stop) check(run.sf_finish(0, 0) && run.sf_finish(1, 0) && run.sf_state(1) === 2, 'finish');
    traces.push(trace);
  }
  const r = make(4, 2);
  check(r.sf_edge(0, 1, 1, 0) && r.sf_edge(0, 2, 0, 0) && r.sf_compile(), 'dependencies');
  check(r.sf_next() === 0 && r.sf_next() === 3 && r.sf_finish(0, 1) && r.sf_state(0) === 3, 'failure');
  check(r.sf_finish(3, 0) && r.sf_next() === 1 && r.sf_finish(1, 0), 'independent and optional');
  check(r.sf_next() === 2 && !r.sf_progress(2) && r.sf_finish(2, 3), 'blocked');
  const cycle = make(2, 1);
  check(cycle.sf_edge(0, 1, 0, 0) && cycle.sf_edge(1, 0, 0, 0) && !cycle.sf_compile(), 'cycle');
  const missing = ['sf_max_nodes', 'sf_max_edges', 'sf_max_inputs', 'sf_propose', 'sf_connect_checked',
    'sf_missing', 'sf_cycle_group'].filter(name => typeof cycle[name] !== 'function');
  check(!missing.length, 'Missing validation exports: ' + missing.join(', '));
  check(cycle.sf_max_nodes() === 64 && cycle.sf_max_edges() === 256 && cycle.sf_max_inputs() === 1024, 'ABI limits');
  const edit = make(64, 1);
  check(edit.sf_edge(63, 1, 0, 0) && edit.sf_edge(1, 2, 0, 0), 'draft topology');
  check(edit.sf_propose(2, 63, 1, 1) === 3 && edit.sf_propose(63, 63, 1, 1) === 3, 'cycle in proposal');
  check(edit.sf_propose(0, 1, 1, 1) === 0 && edit.sf_propose(2, 63, 1, 2) === 1
    && edit.sf_propose(64, 1, 1, 1) === 1 && edit.sf_propose(0, 1, 0, 0) === 1, 'draft schema checks');
  check(edit.sf_compile() && edit.sf_ready(63) && !edit.sf_ready(1), 'proposals do not mutate the graph');
  const typed = make(3, 1);
  check(typed.sf_output(0, 1) && typed.sf_output(1, 2) && typed.sf_output(2, 1)
    && typed.sf_input(2, 5, 1, 0) && typed.sf_input(2, 6, 1, 1), 'typed draft');
  check(!typed.sf_compile() && typed.sf_missing(2, 5) && !typed.sf_missing(2, 6)
    && !typed.sf_missing(-1, 5), 'required input only');
  check(typed.sf_connect_checked(1, 2, 5, 0) === 1 && typed.sf_connect_checked(0, 2, 5, 0) === 0
    && typed.sf_connect_checked(0, 2, 5, 0) === 2 && !typed.sf_missing(2, 5), 'typed issue codes');
  check(!typed.sf_connect(0, 2, 5, 0) && typed.sf_connect(0, 2, 6, 0) && typed.sf_compile(), 'legacy boolean API');
  const groups = make(64, 1);
  check(groups.sf_edge(1, 63, 0, 0) && groups.sf_edge(63, 1, 0, 0)
    && groups.sf_edge(1, 2, 0, 0) && groups.sf_edge(2, 3, 0, 0) && groups.sf_edge(3, 3, 0, 0)
    && !groups.sf_compile(), 'disjoint cycles');
  check([0, 1, 2, 3, 63, 64].map(index => groups.sf_cycle_group(index)).join() === '-1,1,-1,3,1,-1',
    'cycle members only, including the highest node index');
  return { traces, states: [0,1,2,3].map(i => r.sf_state(i)) };
}
if (typeof window === 'undefined') {
  const { readFile } = await import('node:fs/promises');
  console.log(JSON.stringify(await proof(await readFile(process.argv[2]))));
}
