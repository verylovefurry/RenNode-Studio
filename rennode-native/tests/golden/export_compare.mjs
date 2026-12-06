// Compares two export folders byte for byte: node export_compare.mjs <dirA> <dirB>
import fs from 'fs';
import path from 'path';

const list = (dir, rel = '') =>
  fs.readdirSync(path.join(dir, rel), { withFileTypes: true }).flatMap((e) => {
    const r = rel ? `${rel}/${e.name}` : e.name;
    return e.isDirectory() ? list(dir, r) : [r];
  });

const [a, b] = process.argv.slice(2);
const fa = new Set(list(a)), fb = new Set(list(b));
let failures = 0;
for (const f of fa) if (!fb.has(f)) (failures++, console.log(`only in A: ${f}`));
for (const f of fb) if (!fa.has(f)) (failures++, console.log(`only in B: ${f}`));
let same = 0;
for (const f of fa) {
  if (!fb.has(f)) continue;
  const x = fs.readFileSync(path.join(a, f)), y = fs.readFileSync(path.join(b, f));
  if (x.equals(y)) same++;
  else (failures++, console.log(`differs: ${f}`));
}
console.log(`files ${fa.size}, identical ${same}, failures ${failures}`);
process.exit(failures ? 1 : 0);
