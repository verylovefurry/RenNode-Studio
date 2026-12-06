// Golden outputs for the native port, produced by the existing TypeScript code.
// For every case it writes the normalized project (normalizeProject) and everything compileProjectToRenpy
// returns, so the C++ normalizer and compiler can be compared byte for byte.
// Run from rennode-studio/:  npx tsx ../rennode-native/tests/golden/gen.mts
import fs from 'fs';
import path from 'path';
import { pathToFileURL } from 'url';

const studio = process.cwd();
const imp = (rel: string) => import(pathToFileURL(path.join(studio, rel)).href);
const { normalizeProject, createBlankProject } = await imp('shared/projectDefaults.ts');
const { compileProjectToRenpy } = await imp('shared/renpyCompiler.ts');
const { createStudioTutorialProject } = await imp('core/studioTutorial.ts');

const outRoot = path.resolve(studio, '../rennode-native/tests/golden/out');
fs.rmSync(outRoot, { recursive: true, force: true });

const cases: { name: string; raw: unknown }[] = [];
const projectsRoot = path.resolve(studio, '../projects');
for (const d of fs.readdirSync(projectsRoot)) {
  const file = path.join(projectsRoot, d, 'project.json');
  if (fs.existsSync(file)) cases.push({ name: d, raw: JSON.parse(fs.readFileSync(file, 'utf-8')) });
}
// Fixed ids/times so the generated cases are stable between runs.
const blank = createBlankProject('proj_golden_blank', 'Golden Blank');
const tutorial = createStudioTutorialProject('proj_golden_tutorial', 'Golden Tutorial', '');
for (const p of [blank, tutorial]) p.createdAt = p.updatedAt = '2026-01-01T00:00:00.000Z';
cases.push({ name: 'gen_blank', raw: blank }, { name: 'gen_tutorial', raw: tutorial });
cases.push({ name: 'gen_coverage', raw: coverageProject(createStudioTutorialProject('proj_golden_cov', '커버리지', '')) });
cases.push({ name: 'gen_legacy', raw: legacyProject() }, { name: 'gen_legacy2', raw: legacyProject2() });

/** A project in an older schema: missing arrays/settings, old title-screen fields, partial presets. */
// eslint-disable-next-line @typescript-eslint/no-explicit-any
function legacyProject(): any {
  const p = createBlankProject('proj_golden_legacy', '옛 프로젝트');
  p.createdAt = p.updatedAt = '2026-01-01T00:00:00.000Z';
  for (const k of ['videos', 'plugins', 'fonts', 'images', 'rawFiles']) delete p[k];
  p.animations = null;
  delete p.settings.fonts;
  p.settings.studioUi = 'yes';
  p.settings.gameTitle = '';
  p.titleScreen = {
    titleText: '옛 제목',
    titleXAlign: 0.95,
    titleYAlign: 0.3,
    menuLayout: 'bottom',
    menuFontSize: 20,
    buttons: [
      { id: 'start', label: '시작', visible: true },
      { id: 'load', label: '불러오기', visible: false },
      { id: 'quit', label: 'Quit', visible: true },
    ],
  };
  const pr = p.uiPresets[0];
  delete pr.layers;
  delete pr.quickStyle;
  delete pr.title;
  delete pr.pluginLayers;
  delete pr.quickButtons;
  pr.layout = { ...pr.layout, quickMenu: { x: 0.4, y: 0.9 } };
  delete pr.gameMenus.save;
  delete pr.gameMenus.history.panel;
  pr.gameMenus.history.historyMode = '';
  delete pr.gameMenus.load.slots;
  pr.gameMenus.preferences.buttons = [{ id: 'nav_main', label: '타이틀로', x: 0.1 }, { id: 'nav_return', label: '돌아가기', w: 0.2 }];
  const second = JSON.parse(JSON.stringify(p.uiPresets[0]));
  second.id = 'preset_old2';
  delete second.layout;
  second.title = { titleText: 'x', menuLayout: 'right', buttons: [] };
  delete second.gameMenus;
  p.uiPresets.push(second);
  p.scripts.push({ id: 'script_b', fileName: 'b.rpy', title: '' }, { id: 'script_c', fileName: 'c.rpy', title: '씨' });
  p.nodes[1].scriptId = 'gone';
  delete p.nodes[2].scriptId;
  return p;
}

/** Older still: presets without slots are replaced, scripts are missing entirely. */
// eslint-disable-next-line @typescript-eslint/no-explicit-any
function legacyProject2(): any {
  const p = createBlankProject('proj_golden_legacy2', 'Legacy 2');
  p.createdAt = p.updatedAt = '2026-01-01T00:00:00.000Z';
  delete p.uiPresets[0].slots;
  delete p.scripts;
  delete p.titleScreen;
  p.titleScreen = { titlePos: { x: 0.1, y: 0.2 }, titleXAlign: 0.5, titleYAlign: 0.5, menuPos: { x: 0.3, y: 0.3 }, menuLayout: 'center', layers: 'bad' };
  return p;
}

/**
 * Every node type with its option variants, odd/missing values, fonts, animations, plugins and non-ASCII
 * asset names, chained in one extra chapter, so code paths the real projects never reach are compared too.
 */
// eslint-disable-next-line @typescript-eslint/no-explicit-any
function coverageProject(p: any) {
  p.createdAt = p.updatedAt = '2026-01-01T00:00:00.000Z';
  p.fonts = [
    { id: 'font_a', name: '나눔', family: '나눔', filePath: 'assets/fonts/나눔 고딕.ttf', faceIndex: 1 },
    { id: 'font_b', name: 'B', family: 'B', filePath: 'assets/fonts/b.otf' },
  ];
  p.settings.fonts = { global: '', dialogue: 'font_a', name: 'builtin:korean', ui: '', title: 'builtin:dejavu' };
  p.settings.typingSfxVolume = 0.125;
  p.animations = {
    'assets/bg/움짤.gif': { imageName: 'rn_anim_cov', frames: ['assets/anim/cov/f0.png', 'assets/anim/cov/f1.png'], delays: [0.05] },
  };
  p.images = [
    { id: 'im1', name: '3 Stars!', imageTag: '', filePath: 'assets/images/별.png' },
    { id: 'im2', name: '3 stars', imageTag: '', filePath: 'assets/bg/움짤.gif' },
    { id: 'im3', name: '', imageTag: '', filePath: 'assets/images/x.png' },
  ];
  p.backgrounds.push({ id: 'bg_k', name: '교실 (밤)', folder: '', tags: [], filePath: 'assets/bg/교실 밤.jpg' });
  p.characters.push({ id: 'ch_ext', displayName: 'Ext', codeId: 'ext', nameColor: '', sprites: [], external: true, imageTag: 'ext' });
  p.characters[0].dialogueFont = 'font_b';
  p.characters[0].nameFont = 'missing_font';
  p.audio.push({ id: 'au_k', name: '브금', category: 'bgm', folder: '', tags: [], filePath: 'assets/audio/브금.ogg' });
  p.videos = [{ id: 'vid1', name: '영상', filePath: 'assets/video/op.webm' }];
  p.plugins = [
    { id: 'pl1', name: '폰', description: '', author: '', enabled: true, code: 'screen phone(): # memo\r\n\r\n        text "hi"\nscreen bad\nscreen  tabs(x):\n' },
    { id: 'pl2', name: 'off', description: '', author: 'me', enabled: false, code: 'screen nope():\n    pass' },
    { id: 'pl3', name: 'blank', description: '', author: 'me', enabled: true, code: '   ' },
  ];
  p.variables.push(
    { id: 'v1', name: '호감도', type: 'number', defaultValue: 2.5 },
    { id: 'v2', name: 'flag x', type: 'boolean', defaultValue: 'true', persistent: true },
    { id: 'v3', name: '이름', type: 'string', defaultValue: 'A"B\\C' },
    { id: 'v4', name: '3d', type: 'number' },
  );
  const sid = 'script_cov';
  p.scripts.push({ id: sid, fileName: 'dir/Cov Chapter.RPY', title: '', preamble: 'init python:\n    x = 1   \n\n', epilogue: '  ' });
  const ch = p.characters[0];
  const sp = ch.sprites[0];
  const nodes: unknown[] = [];
  const edges: unknown[] = [];
  let prev = '';
  let k = 0;
  const add = (type: string, data: Record<string, unknown>, extra: Record<string, unknown> = {}) => {
    const id = `cov_${++k}`;
    nodes.push({ id, type, scriptId: sid, position: { x: k * 300, y: 0 }, data, ...extra });
    if (prev) edges.push({ id: `cove_${k}`, source: prev, target: id });
    prev = id;
    return id;
  };
  add('scriptStart', { title: 'cov' });
  add('dialogue', { speakerId: ch.id, text: '줄1\r\n줄2 [r] [l] "따옴표" \\ \\n [호감도] [없는변수] [] [[이중]', nvl: true, windowAction: 'show', font: 'font_a' }, { comments: ['# 주석', '## 둘째'] });
  add('dialogue', { speakerId: null, text: 'raw \\"x\\"', rawText: true, nvl: true, windowAction: 'hide' });
  add('dialogue', { speakerId: 'ch_ext', text: 'ext', nvl: true, windowAction: 'auto' });
  add('dialogue', { speakerId: 'nobody', text: '' });
  add('event', {
    title: '이벤트',
    operations: [
      { variable: '호감도', operator: '+=', value: 1, valueType: 'number' },
      { variable: '호감도', operator: '/=', value: 0, valueType: 'number' },
      { variable: 'flag x', operator: '=', value: 'TRUE', valueType: 'boolean' },
      { variable: '이름', operator: '=', value: 3, valueType: 'string' },
      { variable: '  ', operator: '=', value: 1, valueType: 'number' },
      { variable: 'new var', operator: '-=', value: 'abc', valueType: 'number', persistent: true },
    ],
  });
  add('bgm', { action: 'stop', audioId: '', fadeOut: 1.5, fadeIn: 0, volume: 1, loop: true });
  add('bgm', { action: 'swap', audioId: 'au_k', fadeOut: 0.5, fadeIn: 2, volume: 0.333, loop: false });
  add('bgm', { action: 'play', audioId: 'au_k', fadeOut: 0, fadeIn: 0 });
  add('bgm', { action: 'play', audioId: 'none', fadeOut: 0, fadeIn: 0, volume: 1 });
  add('sfx', { audioId: 'au_k', volume: 0.7, loop: true });
  add('sfx', { audioId: '' });
  add('voice', { action: 'stop', audioId: '' });
  add('voice', { action: 'play', audioId: 'au_k' });
  add('voice', { action: 'play', audioId: 'x' });
  add('character', { action: 'show', characterId: ch.id, spriteId: sp.id, positionPreset: 'left2', xalign: 0.5, yalign: 1, scale: 1.255, flipX: true, transition: 'dissolve' });
  add('character', { action: 'show', characterId: ch.id, spriteId: 'missing', positionPreset: 'custom', xalign: 0.125, yalign: 1.005, scale: 0, transition: 'fade' });
  add('character', { action: 'show', characterId: ch.id, spriteId: sp.id, placement: 'keep' });
  add('character', { action: 'show', characterId: ch.id, spriteId: sp.id, placement: 'raw', rawAt: '  left  ' });
  add('character', { action: 'show', characterId: ch.id, spriteId: sp.id, placement: 'raw', rawAt: '   ', positionPreset: 'nope' });
  add('character', { action: 'hide', characterId: 'ch_ext', transition: 'none' });
  add('character', { action: 'show', characterId: 'ch_ext' });
  add('character', { action: 'show', characterId: 'nobody' });
  add('characterAnim', { characterId: ch.id, animation: 'shake', repeatCount: 2.5, duration: 0.145, intensity: 12.5 });
  add('characterAnim', { characterId: 'ch_ext', animation: 'jump' });
  add('characterAnim', { characterId: 'x', animation: 'jump' });
  add('characterMove', { characterId: ch.id, positionPreset: 'right3', easing: 'bounce', scale: 0.5, duration: 1.005, flipX: false });
  add('characterMove', { characterId: ch.id, positionPreset: 'custom', xalign: 0.333, yalign: 0.875 });
  for (const t of ['dissolve', 'fadein', 'fadeout', 'mosaic', 'wipeleft', 'wiperight', 'blinds', 'blur', 'none'])
    add('bg', { bgId: t === 'blur' ? 'missing' : 'bg_k', transition: t, duration: t === 'fadeout' ? 0.75 : undefined, fallbackColor: t === 'blur' ? '' : '#123' });
  add('bg', { bgId: 'missing', transition: 'dissolve', fallbackColor: '#ff00aa' });
  for (const e of ['vpunch', 'hpunch', 'flash', 'zoomIn', 'zoomReset']) add('cameraEffect', { effect: e, duration: e === 'zoomIn' ? 0.333 : 0, zoom: e === 'zoomIn' ? 1.5 : undefined });
  add('pause', { seconds: 0, hard: true });
  add('pause', { seconds: 2.345 });
  add('input', { variable: '플레이어 이름', prompt: '', defaultValue: '', maxLength: 0 });
  add('input', { variable: 'player_name', prompt: 'Name?', defaultValue: 'Kim "K"', maxLength: 7.5 });
  add('notify', { message: '알림 "!"' });
  add('notify', {});
  add('video', { videoId: 'vid1' });
  add('video', { videoId: 'nope' });
  add('nvlMode', { action: 'show' });
  add('nvlMode', {});
  add('uiChange', { presetId: p.uiPresets[1].id });
  add('uiChange', { presetId: 'nope' });
  add('code', { title: 'c', code: '' });
  add('code', { title: 'c', code: '$ a = 1\r\n\r\n    $ b = 2\r  \n' });
  add('call', { targetLabel: 'tutorial_menu' });
  add('call', { targetLabel: '없는 라벨' });
  add('call', {});
  // choice with conditions → branches that end in different ways
  const choice = add('choice', {
    promptText: '  고르기  ',
    speakerId: ch.id,
    options: [
      { id: 'a', text: '하나 [호감도]', hasCondition: true, condition: { variable: '호감도', operator: '>=', valueType: 'number', value: '3' } },
      { id: 'b', text: '', hasCondition: true, condition: { expression: '  renpy.random.random() > 0.5 ' } },
      { id: 'c', text: '셋', hasCondition: true, condition: { variable: '', operator: '==', valueType: 'boolean', value: true } },
      { id: 'd', text: '넷' },
    ],
  });
  prev = '';
  const ifNode = add('if', { condition: { variable: 'flag x', operator: '==', valueType: 'boolean', value: 'false' } });
  edges.push({ id: 'cov_ca', source: choice, target: ifNode, sourceHandle: 'opt-a' });
  prev = '';
  const endA = add('end', { endingTitle: '해피 엔딩' });
  edges.push({ id: 'cov_it', source: ifNode, target: endA, sourceHandle: 'true' });
  prev = '';
  const ifNoCond = add('if', {});
  edges.push({ id: 'cov_cb', source: choice, target: ifNoCond, sourceHandle: 'opt-b' });
  edges.push({ id: 'cov_inc', source: ifNoCond, target: endA, sourceHandle: 'false' });
  prev = '';
  const jmp = add('jump', { targetLabel: 'tut03_cheer' });
  edges.push({ id: 'cov_cc', source: choice, target: jmp, sourceHandle: 'opt-c' });
  prev = '';
  const back = add('dialogue', { speakerId: null, text: '루프' });
  edges.push({ id: 'cov_cd', source: choice, target: back, sourceHandle: 'opt-d' });
  edges.push({ id: 'cov_loop', source: back, target: choice });
  prev = '';
  add('choice', { promptText: '', options: [] });
  add('memo', { text: 'memo is ignored' });
  add('scriptSwitch', { targetScriptId: 'nope' });
  p.nodes.push(...nodes);
  p.edges.push(...edges);
  return p;
}

for (const c of cases) {
  const dir = path.join(outRoot, c.name);
  fs.mkdirSync(path.join(dir, 'scripts'), { recursive: true });
  fs.writeFileSync(path.join(dir, 'input.json'), JSON.stringify(c.raw, null, 2));
  const { project, changed } = normalizeProject(JSON.parse(JSON.stringify(c.raw)));
  fs.writeFileSync(path.join(dir, 'normalized.json'), JSON.stringify(project, null, 2));
  const b = compileProjectToRenpy(project);
  for (const s of b.scriptFiles) fs.writeFileSync(path.join(dir, 'scripts', s.fileName.replace(/[\\/]/g, '__')), s.content);
  fs.writeFileSync(path.join(dir, 'characters.rpy'), b.charactersRpy);
  fs.writeFileSync(path.join(dir, 'transforms.rpy'), b.transformsRpy);
  if (b.uiPresetsRpy !== null) fs.writeFileSync(path.join(dir, 'ui.rpy'), b.uiPresetsRpy);
  fs.writeFileSync(path.join(dir, 'plugins.rpy'), b.pluginsRpy);
  fs.writeFileSync(
    path.join(dir, 'meta.json'),
    JSON.stringify({ normalizeChanged: changed, scriptFiles: b.scriptFiles.map((s: { fileName: string }) => s.fileName), fontPatch: b.fontPatch, varNameMap: b.varNameMap }, null, 2)
  );
  console.log(`${c.name}: ${b.scriptFiles.length} scripts${b.uiPresetsRpy === null ? ', no studio UI' : ''}${changed ? ', normalize changed it' : ''}`);
}
