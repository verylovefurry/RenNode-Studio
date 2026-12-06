// Golden outputs for the native importer (src/Importer.cpp), produced by the TypeScript one.
//  1. Whole-folder import of the SDK's tutorial (then chained like the app does) and the_question
//  2. .rpy files added to a blank project (name clashes get _2, _3 …)
//  3. The RenNode Studio tutorial project
//  4. Folders and files the copyright check refuses (spec + expected message)
// Run from rennode-studio/:  npx tsx ../rennode-native/tests/golden/gen_import.mts <sdkDir>
import fs from 'fs';
import os from 'os';
import path from 'path';
import { pathToFileURL } from 'url';

// Fixed clock: createBlankProject stamps updatedAt, importScriptFilesIntoProject uses Date.now() in ids.
const FIXED = Date.UTC(2026, 0, 1);
const RealDate = Date;
globalThis.Date = class extends RealDate {
  constructor(...args: unknown[]) {
    super(...((args.length ? args : [FIXED]) as [number]));
  }
  static now() {
    return FIXED;
  }
} as DateConstructor;

const studio = process.cwd();
const imp = (rel: string) => import(pathToFileURL(path.join(studio, rel)).href);
const importer = await imp('core/renpyImporter.ts');
const { arrangeTutorialProject } = await imp('core/tutorialArrangement.ts');
const { createStudioTutorialProject } = await imp('core/studioTutorial.ts');
const { createBlankProject } = await imp('shared/projectDefaults.ts');

const sdk = path.resolve(process.argv[2]);
const outDir = path.resolve(studio, '../rennode-native/tests/golden/import');
fs.rmSync(outDir, { recursive: true, force: true });
fs.mkdirSync(outDir, { recursive: true });
const write = (name: string, data: unknown) => fs.writeFileSync(path.join(outDir, `${name}.json`), JSON.stringify(data, null, 2));
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'rn-import-'));

const listFiles = (dir: string, rel = ''): string[] =>
  fs.existsSync(dir)
    ? fs.readdirSync(dir, { withFileTypes: true }).flatMap((e) => {
        const r = rel ? `${rel}/${e.name}` : e.name;
        return e.isDirectory() ? listFiles(path.join(dir, e.name), r) : [r];
      })
    : [];

// 1. whole folders
for (const [name, folder, tutorial] of [
  ['tutorial', 'tutorial', true],
  ['the_question', 'the_question', false],
] as const) {
  const projectDir = path.join(tmp, name);
  fs.mkdirSync(projectDir, { recursive: true });
  const r = importer.importRenpyProjectFolder({ sourceDir: path.join(sdk, folder), projectId: `proj_${name}`, projectDir, name, sdkPath: sdk });
  let project = r.project;
  let linked = -1;
  if (tutorial) ({ project, linked } = arrangeTutorialProject(project, path.join(sdk, folder, 'game')));
  write(`folder_${name}`, {
    source: folder,
    projectId: `proj_${name}`,
    name,
    tutorial,
    project,
    warnings: r.warnings,
    chapterCount: r.chapterCount,
    codeNodeCount: r.codeNodeCount,
    linked,
    copied: listFiles(path.join(projectDir, 'game')).sort(),
  });
}

// 2. chapter files into a blank project
{
  const base = createBlankProject('proj_files', 'files', '');
  const sources = ['the_question/game/script.rpy', 'tutorial/game/tutorial_atl.rpy', 'the_question/game/script.rpy'];
  const r = importer.importScriptFilesIntoProject(base, sources.map((s) => path.join(sdk, s)));
  write('files', { base, sources, stamp: FIXED.toString(36), project: r.project, warnings: r.warnings, chapterCount: r.chapterCount, codeNodeCount: r.codeNodeCount });
}

// 3. the studio tutorial
write('studio_tutorial', { id: 'proj_tut', name: '튜토리얼', project: createStudioTutorialProject('proj_tut', '튜토리얼', sdk) });

// 4. refused input
const message = (fn: () => void) => {
  try {
    fn();
    return '';
  } catch (e) {
    return (e as Error).message;
  }
};
const folders: { name: string; files: Record<string, string> }[] = [
  { name: 'archive', files: { 'game/script.rpy': 'label start:\n    "hi"\n', 'game/archive.rpa': 'x', 'game/images.rpa': 'x', 'game/a.rpi': 'x', 'game/b.rpak': 'x' } },
  { name: 'exe', files: { 'game/script.rpy': 'label start:\n    "hi"\n', 'Game.exe': 'x' } },
  { name: 'engine', files: { 'game/script.rpy': 'label start:\n', 'renpy/__init__.py': '', 'lib/py3-windows-x86_64/python.exe.txt': '' } },
  { name: 'orphan', files: { 'game/script.rpyc': 'x', 'game/options.rpy': 'define config.name = "x"\n', 'game/options.rpyc': 'x' } },
  { name: 'decompiled', files: { 'game/script.rpy': '# Decompiled by unrpyc: https://example.invalid\nlabel start:\n' } },
  { name: 'decompiled2', files: { 'game/a.rpy': 'label start:\n', 'game/b.rpy': '# made with   un.rpyc v2\nlabel b:\n' } },
  { name: 'norpy', files: { 'game/readme.txt': 'nothing' } },
  { name: 'nolabel', files: { 'game/screens.rpy': 'screen x():\n    pass\n' } },
  { name: 'ok', files: { 'game/script.rpy': 'label start:\n    "hi"\n', 'game/cache/x.rpa': 'x', 'game/saves/1.save': 'x' } },
];
const blocked = folders.map((f) => {
  const root = path.join(tmp, 'blocked', f.name);
  for (const [rel, text] of Object.entries(f.files)) {
    fs.mkdirSync(path.dirname(path.join(root, rel)), { recursive: true });
    fs.writeFileSync(path.join(root, rel), text);
  }
  const projectDir = path.join(tmp, 'blocked-out', f.name);
  fs.mkdirSync(projectDir, { recursive: true });
  return {
    ...f,
    assert: message(() => importer.assertImportableFolder(root)),
    import: message(() => importer.importRenpyProjectFolder({ sourceDir: root, projectId: 'p', projectDir, name: f.name, sdkPath: '' })),
  };
});
const scripts = [
  { label: 'C:\\x\\notes.txt', content: 'label start:\n' },
  { label: 'C:\\x\\ok.rpy', content: 'label start:\n' },
  { label: 'C:\\x\\dec.rpy', content: '\n\n# Decompiled  by\tsomething\n' },
  { label: 'C:\\x\\tool.rpy', content: '# RPATool extracted\n' },
  { label: 'C:\\x\\word.rpy', content: '# unrpycx is not the tool\n' },
].map((s) => ({ ...s, error: message(() => importer.assertImportableScript(s.label, s.content)) }));
write('blocked', { folders: blocked, scripts });

fs.rmSync(tmp, { recursive: true, force: true });
console.log(`import golden written to ${outDir}`);
