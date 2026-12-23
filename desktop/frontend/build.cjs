const path = require('node:path');
const fs = require('node:fs');
const esbuild = require('esbuild');
const root = path.resolve(__dirname, '../..');
const version = fs.readFileSync(path.join(root, 'VERSION'), 'utf8').trim();
const out = path.join(root, 'build', 'desktop', 'ui');
const read = (name) => fs.readFileSync(path.join(__dirname, 'src', name), 'utf8');
const spec = JSON.parse(fs.readFileSync(path.join(root, 'shared/protocol/r3.json'), 'utf8'));
const layout = {
  definitions: spec.keys.map((k) => [k.label, k.secondary, ...k.rect]),
  chain: spec.keys.map((_, i) => spec.keys.findIndex((k) => k.led === i)),
};
fs.mkdirSync(out, { recursive: true });
fs.cpSync(path.join(__dirname, 'public'), out, { recursive: true });
let html = read('index.html').replaceAll('__VERSION__', version);
for (const slot of ['KEYMAP', 'MODULES', 'CAST']) {
  const match = `<!-- ${slot} -->`;
  if (html.split(match).length !== 2) throw Error('Template slot: ' + slot);
  html = html.replace(match, () => read(slot.toLowerCase() + '.html'));
}
fs.writeFileSync(path.join(out, 'index.html'), html);
fs.writeFileSync(
  path.join(out, 'model.js'),
  'window.R3Layout=' + JSON.stringify(layout) + ';\n' + read('effects.js') + '\n' + read('model.js')
);
fs.writeFileSync(
  path.join(out, 'studio.css'),
  read('studio.css') + '\n' + read('modules.css') + '\n' + read('cast.css')
);
esbuild.buildSync({
  entryPoints: [path.join(__dirname, 'src/studio.ts')],
  bundle: true,
  format: 'iife',
  target: 'es2021',
  charset: 'utf8',
  outfile: path.join(out, 'studio.js'),
});
