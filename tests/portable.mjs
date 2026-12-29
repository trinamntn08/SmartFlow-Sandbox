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
  return { traces, states: [0,1,2,3].map(i => r.sf_state(i)) };
}
if (typeof window === 'undefined') {
  const { readFile } = await import('node:fs/promises');
  console.log(JSON.stringify(await proof(await readFile(process.argv[2]))));
}
