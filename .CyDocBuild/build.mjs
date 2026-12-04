import { readFile, mkdir, copyFile, writeFile } from 'node:fs/promises';
import { spawnSync } from 'node:child_process';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = dirname(fileURLToPath(import.meta.url));
const packageRoot = join(root, 'node_modules', 'cydoc');
const metadata = JSON.parse(await readFile(join(packageRoot, 'package.json'), 'utf8'));
if (metadata.version !== '0.2.0') throw new Error(`CyDoc 0.2.0 is required; found ${metadata.version}`);
const command = process.argv[2] ?? 'build';
if (!['build', 'check'].includes(command)) throw new Error('Expected build or check');
const result = spawnSync(process.execPath, [join(packageRoot, 'tools', 'cli.mjs'), command,
  join(root, 'cydoc.config.json')], { cwd: root, stdio: 'inherit' });
if (result.error) throw result.error;
if (result.status === 0) {
  const data = join(root, '..', 'Documentation', 'DocData');
  await mkdir(join(data, 'licenses'), { recursive: true });
  await copyFile(join(packageRoot, 'LICENSE'), join(data, 'licenses', 'CyDoc-MIT.txt'));
  await writeFile(join(data, 'cydoc-version.json'), JSON.stringify({ name: metadata.name, version: metadata.version }, null, 2) + '\n');
}
process.exitCode = result.status ?? 1;
