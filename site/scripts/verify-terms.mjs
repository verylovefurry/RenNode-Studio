import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import ts from 'typescript';

const SITE_DIR = path.resolve(import.meta.dirname, '..');
const TMP_DIR = path.join(SITE_DIR, '.verify-terms-tmp');

function transpileDir(srcDir, outDir) {
  fs.mkdirSync(outDir, { recursive: true });
  for (const entry of fs.readdirSync(srcDir, { withFileTypes: true })) {
    const srcPath = path.join(srcDir, entry.name);
    const outPath = path.join(outDir, entry.name);
    if (entry.isDirectory()) {
      transpileDir(srcPath, outPath);
    } else if (entry.name.endsWith('.ts')) {
      const source = fs.readFileSync(srcPath, 'utf8');
      const compiled = ts.transpileModule(source, {
        compilerOptions: {
          module: ts.ModuleKind.ESNext,
          target: ts.ScriptTarget.ES2022,
          moduleResolution: ts.ModuleResolutionKind.Bundler,
        },
        fileName: srcPath,
      });
      // Rewrite relative imports to append .js so Node ESM resolves them cleanly
      const rewritten = compiled.outputText.replace(
        /from\s+(['"])(\.\.?\/[^'"]+?)(?:\.ts)?\1/g,
        (_m, q, p) => `from ${q}${p}.js${q}`,
      );
      fs.writeFileSync(outPath.replace(/\.ts$/, '.js'), rewritten, 'utf8');
    }
  }
}

function flattenBundleText(docs) {
  return docs
    .map((d) =>
      [
        d.title,
        d.summary,
        ...d.articles.flatMap((a) => [
          a.title,
          ...a.paragraphs.map((p) => p.text),
          ...(a.bullets ?? []).map((b) => b.text),
        ]),
      ].join('\n'),
    )
    .join('\n');
}

async function main() {
  fs.rmSync(TMP_DIR, { recursive: true, force: true });
  transpileDir(path.join(SITE_DIR, 'src/terms'), path.join(TMP_DIR, 'terms'));

  const load = (rel) => import(pathToFileURL(path.join(TMP_DIR, rel)).href);
  const { RELEASED_FEATURES, filterVisibleTerms } = await load('terms/features.js');
  const { formatArticleHeading } = await load('terms/types.js');
  const { TERMS_KO } = await load('terms/content-ko.js');
  const { TERMS_EN } = await load('terms/content-en.js');
  const { TERMS_JA } = await load('terms/content-ja.js');
  const { TERMS_ZH_HANS } = await load('terms/content-zh-hans.js');
  const { TERMS_ZH_HANT } = await load('terms/content-zh-hant.js');

  const bundles = {
    ko: TERMS_KO,
    en: TERMS_EN,
    ja: TERMS_JA,
    'zh-Hans': TERMS_ZH_HANS,
    'zh-Hant': TERMS_ZH_HANT,
  };

  const allOnFlags = Object.fromEntries(
    Object.keys(RELEASED_FEATURES).map((k) => [k, true]),
  );

  // 1. Check current RELEASED_FEATURES hides unimplemented terms completely
  for (const [lang, bundle] of Object.entries(bundles)) {
    const visible = filterVisibleTerms(bundle.docs, RELEASED_FEATURES);
    assert(visible.length >= 3, `${lang}: expected at least 3 baseline docs`);
    const text = flattenBundleText(visible);

    if (!RELEASED_FEATURES.assetStore) {
      assert(!text.includes('봉투 암호화'), `${lang}: unreleased assetStore leaked`);
      assert(!text.includes('Envelope Encryption'), `${lang}: unreleased assetStore leaked`);
      assert(!text.includes('国税庁'), `${lang}: unreleased assetStore leaked`);
      assert(!text.includes('国税厅'), `${lang}: unreleased assetStore leaked`);
      assert(!text.includes('國稅廳'), `${lang}: unreleased assetStore leaked`);
    }
    if (!RELEASED_FEATURES.localAi) {
      assert(!text.includes('Zero-Text'), `${lang}: unreleased localAi leaked`);
    }
    if (!RELEASED_FEATURES.cloudCollab) {
      assert(!text.includes('Cloud Basic'), `${lang}: unreleased cloudCollab leaked`);
    }
    if (!RELEASED_FEATURES.cloudBuild) {
      assert(!/20\s*(회|次|回)|20\/month/.test(text), `${lang}: unreleased cloudBuild quota leaked`);
    }
    if (RELEASED_FEATURES.cloudCollab) {
      assert(text.includes('Cloud Basic') && text.includes('Cloud Team'), `${lang}: cloudCollab plans missing`);
    }
    if (!RELEASED_FEATURES.paidLicense) {
      assert(!text.includes('Creator Edition'), `${lang}: unreleased paidLicense leaked`);
    }

    // Verify dynamic numbering produces contiguous articles with zero gaps and zero banned dashes
    for (const doc of visible) {
      doc.articles.forEach((art, idx) => {
        const heading = formatArticleHeading(lang, idx + 1, art.title);
        assert(heading.includes(String(idx + 1)), `${lang}: missing article index`);
      });
    }
    assert(!/[–—]/.test(text), `${lang}: found en-dash or em-dash in visible terms`);
  }

  // 2. Check all flags enabled reveals all 6 docs and required Asset Store / AI / Cloud policies
  for (const [lang, bundle] of Object.entries(bundles)) {
    const allDocs = filterVisibleTerms(bundle.docs, allOnFlags);
    assert.equal(allDocs.length, 6, `${lang}: expected all 6 documents when all flags true`);
    const text = flattenBundleText(allDocs);
    assert(!/[–—]/.test(text), `${lang}: found en-dash or em-dash in full terms`);
  }

  const koFullText = flattenBundleText(filterVisibleTerms(TERMS_KO.docs, allOnFlags));
  for (const required of [
    'Cloudflare R2',
    '호스팅어 KVM 2',
    '봉투 암호화',
    '메모리 전용 복호화',
    'Base64',
    '통신판매중개업을 통한 디지털 상품',
    '생성형 AI 모델 학습',
    '외부 링크(URL 및 우회 좌표 표기 포함)',
    '프로필 SNS 링크',
    '자체 미디어 뷰어',
    '등록비와 보증금은 0원',
    '기본 20%',
    '15%',
    '원천징수',
    '분기별로 국세청에 판매대행 자료를 제출',
    '성적인 요소',
  ]) {
    assert(koFullText.includes(required), `Missing required KO policy text: ${required}`);
  }

  console.log(
    `verify-terms: OK (5 locales, active flags=${Object.entries(RELEASED_FEATURES)
      .filter(([, v]) => v)
      .map(([k]) => k)
      .join(',')})`,
  );
}

main().finally(() => {
  fs.rmSync(TMP_DIR, { recursive: true, force: true });
});
