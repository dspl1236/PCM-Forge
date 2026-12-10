// node tests/gen_toolkit_runsh.js <index.html> <manifest.json> <mod1,mod2,...>
// Prints the run.sh the Toolkit builder (docs/index.html) would put on a stick for these modules,
// module options at their defaults. Used by tests/test_toolkit_runsh.py.
const fs = require('fs');
const [html, manPath, mods] = process.argv.slice(2);
const src = fs.readFileSync(html, 'utf8');
function grab(startMarker) {
  const i = src.indexOf(startMarker);
  if (i < 0) throw new Error('not found: ' + startMarker);
  let depth = 0, j = src.indexOf('{', i);
  for (; j < src.length; j++) {
    if (src[j] === '{') depth++;
    else if (src[j] === '}') { depth--; if (depth === 0) break; }
  }
  return src.slice(i, j + 1) + (startMarker.startsWith('const') ? ';' : '');
}
const code = [grab('const TK_NAMES = {'), grab('function tkRunOrder('), grab('function tkGenerateRunSh(')].join('\n');
const document = { getElementById: () => null };
const fn = new Function('document', code + '\nreturn {tkGenerateRunSh};')(document);
const manifest = JSON.parse(fs.readFileSync(manPath, 'utf8'));
process.stdout.write(fn.tkGenerateRunSh(mods.split(','), manifest));
