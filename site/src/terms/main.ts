import type { AppLang } from '../data/translations';
import { detectInitialLang, isAppLang } from '../i18n';
import { filterVisibleTerms, RELEASED_FEATURES } from './features';
import { TERMS_EN } from './content-en';
import { TERMS_JA } from './content-ja';
import { TERMS_KO } from './content-ko';
import { TERMS_ZH_HANS } from './content-zh-hans';
import { TERMS_ZH_HANT } from './content-zh-hant';
import { formatArticleHeading, type TermDocument, type TermsLocaleBundle } from './types';

const STORAGE_KEY = 'rennode_site_lang';

const BUNDLES: Record<AppLang, TermsLocaleBundle> = {
  ko: TERMS_KO,
  en: TERMS_EN,
  ja: TERMS_JA,
  'zh-Hans': TERMS_ZH_HANS,
  'zh-Hant': TERMS_ZH_HANT,
};

let currentLang: AppLang = detectInitialLang();
let activeDocId = 'service-terms';

function getVisibleDocs(lang: AppLang): TermDocument[] {
  const bundle = BUNDLES[lang] ?? BUNDLES.ko;
  return filterVisibleTerms(bundle.docs, RELEASED_FEATURES);
}

function parseHash(): { docId: string; articleId?: string } {
  const raw = decodeURIComponent(window.location.hash.replace(/^#/, ''));
  if (!raw) return { docId: 'service-terms' };
  const [docId, articleId] = raw.split('/');
  return { docId: docId || 'service-terms', articleId };
}

function el<K extends keyof HTMLElementTagNameMap>(
  tag: K,
  className?: string,
  text?: string,
): HTMLElementTagNameMap[K] {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
}

function applyUiChrome(lang: AppLang): void {
  const bundle = BUNDLES[lang] ?? BUNDLES.ko;
  const { ui } = bundle;
  document.documentElement.lang = ui.htmlLang;
  document.title = ui.pageTitle;

  const metaDesc = document.querySelector('meta[name="description"]');
  if (metaDesc) metaDesc.setAttribute('content', ui.pageDesc);

  const setText = (selector: string, val: string) => {
    document.querySelectorAll<HTMLElement>(selector).forEach((node) => {
      node.textContent = val;
    });
  };
  const setAria = (selector: string, val: string) => {
    document.querySelectorAll<HTMLElement>(selector).forEach((node) => {
      node.setAttribute('aria-label', val);
    });
  };

  setText('[data-terms-ui="skipToContent"]', ui.skipToContent);
  setAria('[data-terms-ui-aria="homeAriaLabel"]', ui.homeAriaLabel);
  setAria('[data-terms-ui-aria="langSelectAria"]', ui.langSelectAria);
  setAria('[data-terms-ui-aria="menuToggleAria"]', ui.menuToggleAria);
  setAria('[data-terms-ui-aria="navAriaLabel"]', ui.navAriaLabel);
  setAria('[data-terms-ui-aria="footerLangsAria"]', ui.footerLangsAria);

  setText('[data-terms-ui="navProduct"]', ui.navProduct);
  setText('[data-terms-ui="navDownload"]', ui.navDownload);
  setText('[data-terms-ui="navPricing"]', ui.navPricing);
  setText('[data-terms-ui="navManual"]', ui.navManual);
  setText('[data-terms-ui="navTerms"]', ui.navTerms);
  setText('[data-terms-ui="tocToggleLabel"]', ui.tocToggleLabel);
  setText('[data-terms-ui="tocHeading"]', ui.tocHeading);
  setText('[data-terms-ui="footerNote"]', ui.footerNote);
  setText('[data-terms-ui="footerSdkNote"]', ui.footerSdkNote);
  setText('[data-terms-ui="footerContact"]', ui.footerContact);

  const select = document.getElementById('lang-select') as HTMLSelectElement | null;
  if (select && select.value !== lang) select.value = lang;

  document.querySelectorAll<HTMLAnchorElement>('[data-lang-link]').forEach((link) => {
    const active = link.dataset.langLink === lang;
    link.setAttribute('aria-current', active ? 'true' : 'false');
  });

  document.querySelectorAll<HTMLAnchorElement>('[data-keep-lang]').forEach((link) => {
    const base = link.getAttribute('data-base-href');
    if (!base) return;
    const [pathOnly, hashPart] = base.split('#');
    link.href = `${pathOnly}?lang=${encodeURIComponent(lang)}${hashPart ? `#${hashPart}` : ''}`;
  });
}

function render(scrollTargetArticleId?: string): void {
  const bundle = BUNDLES[currentLang] ?? BUNDLES.ko;
  const { ui } = bundle;
  const docs = getVisibleDocs(currentLang);
  const currentDoc = docs.find((d) => d.id === activeDocId) ?? docs[0];
  if (!currentDoc) return;
  activeDocId = currentDoc.id;

  const tocDocs = document.getElementById('terms-toc-docs');
  const tocArticles = document.getElementById('terms-toc-articles');
  const tocArticlesHeading = document.getElementById('terms-toc-articles-heading');
  const tocCurrent = document.getElementById('terms-toc-current');
  const root = document.getElementById('terms-doc');
  if (!tocDocs || !tocArticles || !tocArticlesHeading || !tocCurrent || !root) return;

  tocCurrent.textContent = currentDoc.shortTitle;

  tocDocs.replaceChildren();
  for (const doc of docs) {
    const li = el('li', 'terms-toc__doc-item');
    const btn = el('button', 'terms-toc__doc-btn');
    btn.type = 'button';
    btn.setAttribute('aria-current', doc.id === currentDoc.id ? 'page' : 'false');
    const titleSpan = el('span', '', doc.shortTitle);
    const countSpan = el('span', 'terms-toc__doc-count', `${doc.articles.length}${ui.docCountLabel}`);
    btn.append(titleSpan, countSpan);
    btn.addEventListener('click', () => {
      window.location.hash = `#${doc.id}`;
      setMobileTocOpen(false);
    });
    li.appendChild(btn);
    tocDocs.appendChild(li);
  }

  tocArticlesHeading.textContent = ui.tocArticlesLabel;
  tocArticles.replaceChildren();
  currentDoc.articles.forEach((article, idx) => {
    const li = el('li');
    const link = el('a', 'terms-toc__link');
    link.href = `#${currentDoc.id}/${article.id}`;
    const numSpan = el('span', 'terms-toc__num', String(idx + 1).padStart(2, '0'));
    const labelSpan = el('span', '', article.title);
    link.append(numSpan, labelSpan);
    link.addEventListener('click', () => setMobileTocOpen(false));
    li.appendChild(link);
    tocArticles.appendChild(li);
  });

  // Render document pane
  root.replaceChildren();

  const notices = el('div', 'terms-notices');
  const gov = el('div', 'terms-notice');
  gov.appendChild(el('p', '', ui.governingNotice));
  const scope = el('div', 'terms-notice terms-notice--scope');
  scope.appendChild(el('p', '', ui.featureScopeNote));
  notices.append(gov, scope);
  root.appendChild(notices);

  const head = el('header', 'terms-doc__head');
  const meta = el('div', 'terms-doc__meta');
  meta.appendChild(
    el('span', 'terms-doc__effective', `${ui.effectiveLabel}: ${currentDoc.effectiveDate}`),
  );
  const printBtn = el('button', 'btn-inline', ui.printBtn);
  printBtn.type = 'button';
  printBtn.addEventListener('click', () => window.print());
  meta.appendChild(printBtn);

  const h1 = el('h1', '', currentDoc.title);
  h1.id = 'doc-title';
  const lead = el('p', 'terms-doc__lead', currentDoc.summary);
  head.append(meta, h1, lead);
  root.appendChild(head);

  const articleList = el('div', 'terms-articles');
  currentDoc.articles.forEach((article, idx) => {
    const sec = el('section', 'terms-article');
    sec.id = `art-${currentDoc.id}-${article.id}`;
    const headingText = formatArticleHeading(currentLang, idx + 1, article.title);
    sec.appendChild(el('h2', '', headingText));

    for (const p of article.paragraphs) {
      sec.appendChild(el('p', '', p.text));
    }
    if (article.bullets && article.bullets.length > 0) {
      const ul = el('ul', 'terms-bullets');
      for (const b of article.bullets) {
        ul.appendChild(el('li', '', b.text));
      }
      sec.appendChild(ul);
    }
    articleList.appendChild(sec);
  });
  root.appendChild(articleList);

  const foot = el('div', 'terms-doc__foot');
  const topLink = el('a', 'btn btn--quiet', ui.backToTop);
  topLink.href = '#top';
  foot.appendChild(topLink);
  root.appendChild(foot);

  if (scrollTargetArticleId) {
    const targetEl = document.getElementById(`art-${currentDoc.id}-${scrollTargetArticleId}`);
    if (targetEl) {
      targetEl.scrollIntoView({ behavior: 'auto', block: 'start' });
    }
  }
}

function setMobileTocOpen(open: boolean): void {
  const toggle = document.getElementById('terms-toc-toggle');
  const panel = document.getElementById('terms-toc-panel');
  if (!toggle || !panel) return;
  toggle.setAttribute('aria-expanded', open ? 'true' : 'false');
  panel.classList.toggle('is-open', open);
}

function switchLanguage(nextLang: AppLang): void {
  currentLang = nextLang;
  try {
    window.localStorage.setItem(STORAGE_KEY, nextLang);
  } catch {
    // ignore storage errors
  }
  const url = new URL(window.location.href);
  url.searchParams.set('lang', nextLang);
  window.history.replaceState({}, '', url.toString());
  applyUiChrome(nextLang);
  render();
}

function init(): void {
  const { docId, articleId } = parseHash();
  activeDocId = docId;

  applyUiChrome(currentLang);
  render(articleId);

  window.addEventListener('hashchange', () => {
    const next = parseHash();
    const docChanged = next.docId !== activeDocId;
    activeDocId = next.docId;
    render(next.articleId);
    if (docChanged && !next.articleId) {
      window.scrollTo({ top: 0, behavior: 'auto' });
    }
  });

  const select = document.getElementById('lang-select') as HTMLSelectElement | null;
  if (select) {
    select.addEventListener('change', () => {
      if (isAppLang(select.value)) {
        switchLanguage(select.value);
      }
    });
  }

  document.querySelectorAll<HTMLAnchorElement>('[data-lang-link]').forEach((link) => {
    link.addEventListener('click', (e) => {
      const target = link.dataset.langLink;
      if (target && isAppLang(target)) {
        e.preventDefault();
        switchLanguage(target);
      }
    });
  });

  const tocToggle = document.getElementById('terms-toc-toggle');
  if (tocToggle) {
    tocToggle.addEventListener('click', () => {
      const open = tocToggle.getAttribute('aria-expanded') !== 'true';
      setMobileTocOpen(open);
    });
  }

  const navToggle = document.getElementById('nav-toggle');
  const nav = document.getElementById('primary-nav');
  if (navToggle && nav) {
    navToggle.addEventListener('click', () => {
      const open = navToggle.getAttribute('aria-expanded') !== 'true';
      navToggle.setAttribute('aria-expanded', open ? 'true' : 'false');
      nav.classList.toggle('is-open', open);
    });
    nav.querySelectorAll('a').forEach((a) => {
      a.addEventListener('click', () => {
        navToggle.setAttribute('aria-expanded', 'false');
        nav.classList.remove('is-open');
      });
    });
  }
}

init();
