# TypeScript SDK

Build the package from a Sandbox source checkout. Use Node 24, TypeScript 6 and the WebAssembly module built from the same commit. The builder resolves TypeScript from the current directory and writes a self-contained ESM package with declarations, a license notice and the embedded coordinator. Use a dedicated output directory. No registry publication or Qt runtime is needed.

```sh
python tools/build_wasm.py build/smartflow.wasm
npm install --no-save --ignore-scripts typescript@6.0.3
node sdk/typescript/build.mjs build/smartflow.wasm build/sdk
node tests/typescript.mjs build/sdk/index.js
node tests/workspace-sdk.mjs build/sdk/workspace.js
```

For application use, install the resulting directory as a local dependency or pass the application's `node_modules/@smartflow/sdk` directory as the output. An optional third argument records the source revision in the package. Run the builder again after changing the pin or cleaning dependencies. The runtime uses WebAssembly, Web Crypto, structured cloning, a monotonic clock and abort signals.

## Run a graph

The [independent example](../../tests/typescript.mjs) registers two operations and doubles 21 to obtain 42. Import `createNodeFactory`, `compileFlow` and `createFlowRunner` from `@smartflow/sdk`. The [registry](src/registry.ts) binds named inputs, one output, algorithms and validated parameters to host callbacks. The [runner](src/run-flow.ts) handles status, previews, cache reuse, progress and cancellation. Supply a stable JSON source identity in `context.source` and include result-affecting settings in the graph or provenance. Use `inspection: true` to retain artifacts. Await cancellation before releasing worker resources and dispose the runner when finished.

A host may keep its existing version 1 runner model with `contract` references. Exchange standalone Sandbox files through `fromSandboxGraph` and `toSandboxGraph` from `@smartflow/sdk/workspace`. The import adapter requires schema 2 with `stepType` and rejects component instances. It projects only the fields supported by the runner. Retain the original when editing documents with extensions. Qt continues to require schema 2.

## Edit and restore

Use the [graph helpers](src/graph-edits.ts) from `@smartflow/sdk` to add, replace and remove steps or connect and disconnect an input. An index addresses one occurrence of an ID in an unfinished draft. Removing the last remaining step is a no-op. Pass a validator to `connectFlowInput` that checks the supplied draft, for example `(draft, from, to) => connectionIssue(draft, registry, from, to)`. On rejection the returned graph is unchanged. Read the current ceilings from `flowLimits`.

Import [canvas calculations](src/canvas.ts) and [history](src/history.ts) from `@smartflow/sdk/workspace`. Use `cardHeight` with the number of visible port rows. `freeSpot` starts one row below the selected card and skips occupied rows. Use `zoomViewport` for anchored zoom and `fitViewport` for the graph bounds. The reducer returned by `workspaceHistory<MyWorkspace>()` retains immutable graph and position snapshots. Use `update` for viewport changes that should survive undo.

For an external scheduler, [invokeOperation](src/operation.ts) takes the registry, versioned request, context and an optional host input check. Supply settled values under `inputs`. The host remains responsible for payload schema validation, recording identity where applicable and resource cleanup. The resolver rejects unsupported versions, checks settings and requires an own, non-null value for each mandatory input.

Use `connectionIssue` for a proposed wire and `compileFlow` for complete validation. Check the resulting edge count after replacing an incoming edge. Read `portableLimits` for node, edge and declared input limits.

Pass `normalizeWorkspace` a graph reader and optional host panels, default selection and source. Imported coordinates are bounded. Set `source` to `autosave` for trusted local coordinates. The [shared defaults](../../src/flow/persistence/workspace-defaults.json) and [fixture](../../tests/fixtures/workspace-normalization.json) define the layout shared with Qt. Application state, recording access and UI controls remain with the host.
