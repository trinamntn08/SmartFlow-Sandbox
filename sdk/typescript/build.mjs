import { execFileSync } from 'node:child_process';
import { copyFileSync, cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { createRequire } from 'node:module';

// Compile in a private directory. Neither the source checkout nor the module needs generated files.
const [wasm, output, revision = 'local'] = process.argv.slice(2);
if (!wasm || !output) throw new Error('Usage: node build.mjs <smartflow.wasm> <package directory> [revision]');
const compiler = createRequire(resolve('package.json')).resolve('typescript/bin/tsc');
const bytes = readFileSync(wasm);
const engine = new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports;
if (engine.sf_version() !== 1 || typeof engine.sf_max_inputs !== 'function') {
  throw new Error('The TypeScript SDK needs a matching Sandbox build with portable validation.');
}
const defaults = JSON.parse(readFileSync(new URL('../../src/flow/persistence/workspace-defaults.json', import.meta.url)));
const scratch = mkdtempSync(join(tmpdir(), 'smartflow-sdk-'));
try {
  const src = join(scratch, 'src');
  const dist = join(scratch, 'dist');
  cpSync(new URL('./src/', import.meta.url), src, { recursive: true });
  writeFileSync(join(src, 'sandbox-binary.ts'),
    'export const sandboxBase64: string = "' + bytes.toString('base64') + '";\n' +
    'export const sandboxRevision: string = ' + JSON.stringify(revision) + ';\n');
  writeFileSync(join(src, 'workspace-defaults.ts'),
    'export const workspaceDefaults = ' + JSON.stringify(defaults) + ' as const;\n');
  writeFileSync(join(scratch, 'tsconfig.json'), JSON.stringify({
    compilerOptions: {
      target: 'ES2024', module: 'ESNext', moduleResolution: 'Bundler', types: [],
      lib: ['ES2024', 'DOM', 'DOM.Iterable'], strict: true, verbatimModuleSyntax: true,
      rootDir: 'src', outDir: 'dist', declaration: true, noEmitOnError: true,
    },
    files: ['src/index.ts', 'src/workspace.ts'],
  }));
  execFileSync(process.execPath, [compiler, '-p', scratch], { stdio: 'inherit', windowsHide: true });
  for (const file of ['package.json', 'LICENSE']) copyFileSync(new URL(file, import.meta.url), join(dist, file));
  mkdirSync(output, { recursive: true });
  cpSync(dist, output, { recursive: true });
} finally {
  rmSync(scratch, { recursive: true, force: true });
}
