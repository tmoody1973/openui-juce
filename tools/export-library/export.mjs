// Exports the OpenUI standard library spec and the Lucide icon SVGs for vendoring.
// Usage: node export.mjs <out-dir>   (writes library.json and icons/*.svg into it)
import { mkdirSync, readdirSync, copyFileSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { dirname, join } from 'node:path';
import { openuiLibrary } from '@openuidev/react-ui/genui-lib';

const out = process.argv[2];
if (!out) throw new Error('usage: node export.mjs <out-dir>');

const spec = openuiLibrary.toSpec();
const count = Object.keys(spec.schema?.properties ?? spec.components ?? {}).length;
mkdirSync(out, { recursive: true });
writeFileSync(join(out, 'library.json'), JSON.stringify(spec, null, 2) + '\n');
console.log(`library.json: ${count} components, root ${spec.root}`);

const require = createRequire(import.meta.url);
const iconsDir = join(dirname(require.resolve('lucide-static/package.json')), 'icons');
mkdirSync(join(out, 'icons'), { recursive: true });
const svgs = readdirSync(iconsDir).filter((f) => f.endsWith('.svg'));
for (const f of svgs) copyFileSync(join(iconsDir, f), join(out, 'icons', f));
console.log(`icons: ${svgs.length} svgs`);
