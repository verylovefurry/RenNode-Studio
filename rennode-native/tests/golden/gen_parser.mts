// Golden outputs for the native .rpy → node parser, produced by the TypeScript parser.
//  1. Round trip: every chapter the compiler produced in tests/golden/out is parsed back the way the
//     "apply code to nodes" button does it (stripStudioGeneratedLines + parseRenpyScript).
//  2. Real Ren'Py syntax: the SDK's tutorial and the_question scripts, parsed like an import.
// Run from rennode-studio/ after gen.mts:  npx tsx ../rennode-native/tests/golden/gen_parser.mts
import fs from 'fs';
import path from 'path';
import { pathToFileURL } from 'url';

const studio = process.cwd();
const imp = (rel: string) => import(pathToFileURL(path.join(studio, rel)).href);
const { parseRenpyScript, createProjectResolvers, stripStudioGeneratedLines } = await imp('shared/renpyParser.ts');
const { buildIdentMaps } = await imp('shared/renpyCompiler.ts');

const golden = path.resolve(studio, '../rennode-native/tests/golden');
const outDir = path.join(golden, 'parser');
fs.rmSync(outDir, { recursive: true, force: true });
fs.mkdirSync(outDir, { recursive: true });

const write = (name: string, data: unknown) => fs.writeFileSync(path.join(outDir, `${name}.json`), JSON.stringify(data, null, 2));
let count = 0;

// 1. compiler → parser round trip
for (const c of fs.readdirSync(path.join(golden, 'out'))) {
  const dir = path.join(golden, 'out', c);
  const project = JSON.parse(fs.readFileSync(path.join(dir, 'normalized.json'), 'utf-8'));
  const varIdents = new Set([...buildIdentMaps(project).varIdent.values()].map((v: string) => v.replace(/^persistent\./, '')));
  const scripts = project.scripts.length ? project.scripts : [{ id: '__default', fileName: 'script.rpy' }];
  for (const s of scripts) {
    const file = path.join(dir, 'scripts', s.fileName.replace(/[\\/]/g, '__'));
    if (!fs.existsSync(file)) continue;
    const source = stripStudioGeneratedLines(fs.readFileSync(file, 'utf-8'), varIdents);
    const { resolvers, newCharacters } = createProjectResolvers(project, 'cv_');
    const result = parseRenpyScript(source, { scriptId: s.id, idPrefix: 'cv_', resolvers });
    write(`${c}__${s.fileName.replace(/[\\/]/g, '__')}`, { input: `out/${c}/scripts/${path.basename(file)}`, project: `out/${c}/normalized.json`, scriptId: s.id, stripped: source, result, newCharacters });
    count++;
  }
}

// 2. Ren'Py SDK scripts as an import into a fresh project
const sdk = path.resolve(studio, "../(참고용)renpy-8.6.1-sdk");
const base = JSON.parse(fs.readFileSync(path.join(golden, 'out', 'gen_blank', 'normalized.json'), 'utf-8'));
for (const game of ['tutorial', 'the_question', 'launcher', 'common']) {
  // launcher/ and renpy/common/ hold the most complex real-world Ren'Py syntax there is.
  const gdir = game === 'common' ? path.join(sdk, 'renpy', 'common') : path.join(sdk, game, 'game');
  if (!fs.existsSync(gdir)) continue;
  for (const f of fs.readdirSync(gdir).filter((x) => x.endsWith('.rpy'))) {
    const source = fs.readFileSync(path.join(gdir, f), 'utf-8');
    const { resolvers, newCharacters } = createProjectResolvers(base, 'imp_');
    const result = parseRenpyScript(source, { scriptId: 'sdk', idPrefix: 'c1_', resolvers, originY: 120 });
    write(`sdk_${game}__${f}`, { input: path.join(gdir, f), project: 'out/gen_blank/normalized.json', scriptId: 'sdk', originY: 120, result, newCharacters });
    count++;
  }
}
console.log(`parser golden files: ${count}`);
