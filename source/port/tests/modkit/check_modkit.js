// check_modkit.js (MODERN-57): runs the mod kit page's pack check (its <script id="pkit-validator">) in node on a
// pack folder or ZIP, with the catalog and page civ64 carries (present/pkit_catalog.inc), or on a kit folder's
// index.html (--kit DIR: the page civ64 wrote).
//   node tests/modkit/check_modkit.js present/pkit_catalog.inc <pack folder|zip> [--json out.json]
//   node tests/modkit/check_modkit.js --kit <kit folder> <pack folder|zip>
// Prints the counts, the errors, the warnings and the missing items; exit 0 when the check ran (whatever it found).
'use strict';
const fs = require('fs');
const path = require('path');

function cUnescape(lit) {
  let out = [];
  for (let i = 0; i < lit.length; i++) {
    const c = lit[i];
    if (c !== '\\') { out.push(lit.charCodeAt(i)); continue; }
    const n = lit[++i];
    if (n === 'n') out.push(10); else if (n === 'r') out.push(13); else if (n === 't') out.push(9);
    else if (n >= '0' && n <= '7') { let k = n; while (k.length < 3 && lit[i + 1] >= '0' && lit[i + 1] <= '7') k += lit[++i]; out.push(parseInt(k, 8)); }
    else out.push(n.charCodeAt(0));
  }
  return Buffer.from(out);
}

function pieces(inc, name) {
  const at = inc.indexOf('static const char *const ' + name + '[] = {');
  if (at < 0) throw new Error('no ' + name);
  const end = inc.indexOf('NULL};', at);
  const body = inc.slice(at, end);
  const bufs = [];
  const re = /^    "((?:[^"\\]|\\.)*)",$/gm;
  let m;
  while ((m = re.exec(body)) !== null) bufs.push(cUnescape(m[1]));
  return Buffer.concat(bufs).toString('utf8');
}

function loadPage(args) {
  if (args[0] === '--kit') return {html: fs.readFileSync(path.join(args[1], 'index.html'), 'utf8'), rest: args.slice(2)};
  const inc = fs.readFileSync(args[0], 'utf8');
  return {html: pieces(inc, 'g_pkit_head') + pieces(inc, 'g_pkit_catalog') + pieces(inc, 'g_pkit_tail'), rest: args.slice(1)};
}

function walk(dir, base, out) {
  for (const e of fs.readdirSync(dir, {withFileTypes: true})) {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) walk(p, base, out);
    else out.push({path: path.relative(base, p).split(path.sep).join('/'), file: p, size: fs.statSync(p).size});
  }
  return out;
}

async function main() {
  const args = process.argv.slice(2);
  const {html, rest} = loadPage(args);
  const cat = html.match(/<script>window\.PKIT_CATALOG=([\s\S]*?);<\/script>/);
  const val = html.match(/<script id="pkit-validator">([\s\S]*?)<\/script>/);
  if (!cat || !val) throw new Error('the page has no catalog or no validator');
  const catalog = JSON.parse(cat[1]);
  const mod = {exports: {}};
  new Function('module', 'TextDecoder', 'DecompressionStream', val[1])(mod, TextDecoder, DecompressionStream);
  const PKIT = mod.exports;
  const target = rest[0];
  let vfs;
  if (fs.statSync(target).isDirectory()) {
    const base = path.dirname(target);
    const files = walk(target, base, []).map(f => ({
      path: f.path, size: f.size,
      slice: (a, b) => ({arrayBuffer: async () => {
        const fd = fs.openSync(f.file, 'r');
        const n = Math.max(0, Math.min(b, f.size) - a);
        const buf = Buffer.alloc(n);
        fs.readSync(fd, buf, 0, n, a);
        fs.closeSync(fd);
        return buf.buffer.slice(buf.byteOffset, buf.byteOffset + n);
      }})
    }));
    vfs = PKIT.listFS(files);
  } else {
    const {Blob} = require('buffer');
    const fd = fs.openSync(target, 'r');
    const size = fs.statSync(target).size;
    // a Blob-like over the file: slice reads on demand (a pack ZIP may be large)
    const fileBlob = (a, b) => ({
      size: b - a,
      slice: (x, y) => fileBlob(a + x, a + Math.min(y === undefined ? b - a : y, b - a)),
      arrayBuffer: async () => { const n = b - a; const buf = Buffer.alloc(n); fs.readSync(fd, buf, 0, n, a); return buf.buffer.slice(buf.byteOffset, buf.byteOffset + n); },
      stream: () => new Blob([fs.readFileSync(target).subarray(a, b)]).stream()
    });
    vfs = await PKIT.zipFS(fileBlob(0, size));
  }
  const R = await PKIT.validate(vfs, catalog);
  const missing = catalog.items.filter(it => it.k && R.status.get(it.id).s !== 'ok').map(it => it.id);
  const ok = catalog.items.filter(it => it.k && R.status.get(it.id).s === 'ok').length;
  const need = catalog.items.filter(it => it.k).length;
  console.log('files ' + R.files + ', root "' + R.root + '"');
  console.log('errors ' + R.errors.length + ', warnings ' + R.warnings.length + ', notes ' + R.infos.length +
              ', used items supplied ' + ok + ' / ' + need + ', missing ' + missing.length);
  R.errors.forEach(e => console.log('E ' + e));
  R.warnings.forEach(e => console.log('W ' + e));
  R.infos.forEach(e => console.log('I ' + e));
  const j = rest.indexOf('--json');
  if (j >= 0) fs.writeFileSync(rest[j + 1], JSON.stringify({errors: R.errors, warnings: R.warnings, infos: R.infos,
                                                           missing, supplied: ok, need, cats: R.cats}, null, 1));
}

main().catch(e => { console.error('FAILED: ' + e.stack); process.exit(1); });
