import { AppLang, SUPPORTED_LANGS, TRANSLATIONS, TranslationDict } from './data/translations';

const STORAGE_KEY = 'rennode_site_lang';

export function isAppLang(value: string | null | undefined): value is AppLang {
  return !!value && (SUPPORTED_LANGS as readonly string[]).includes(value);
}

export function detectInitialLang(): AppLang {
  const params = new URLSearchParams(window.location.search);
  const queryLang = params.get('lang');
  if (isAppLang(queryLang)) return queryLang;

  try {
    const saved = window.localStorage.getItem(STORAGE_KEY);
    if (isAppLang(saved)) return saved;
  } catch {
    // Ignore storage access errors in private contexts
  }

  const navLang = (navigator.language || '').toLowerCase();
  if (navLang.startsWith('en')) return 'en';
  if (navLang.startsWith('ja')) return 'ja';
  if (navLang.startsWith('zh')) {
    if (navLang.includes('tw') || navLang.includes('hk') || navLang.includes('hant')) {
      return 'zh-Hant';
    }
    return 'zh-Hans';
  }
  return 'ko';
}

export function applyLanguage(lang: AppLang, persist = true): TranslationDict {
  const dict = TRANSLATIONS[lang];
  document.documentElement.lang = dict.htmlLang;
  document.title = dict.pageTitle;

  const metaDesc = document.querySelector('meta[name="description"]');
  if (metaDesc) {
    metaDesc.setAttribute('content', dict.pageDesc);
  }

  document.querySelectorAll<HTMLElement>('[data-i18n]').forEach((el) => {
    const key = el.dataset.i18n as keyof TranslationDict | undefined;
    if (key && key in dict) {
      el.textContent = dict[key];
    }
  });

  document.querySelectorAll<HTMLElement>('[data-i18n-aria]').forEach((el) => {
    const key = el.dataset.i18nAria as keyof TranslationDict | undefined;
    if (key && key in dict) {
      el.setAttribute('aria-label', dict[key]);
    }
  });

  document.querySelectorAll<HTMLElement>('[data-i18n-alt]').forEach((el) => {
    const key = el.dataset.i18nAlt as keyof TranslationDict | undefined;
    if (key && key in dict) {
      el.setAttribute('alt', dict[key]);
    }
  });

  const select = document.getElementById('lang-select') as HTMLSelectElement | null;
  if (select && select.value !== lang) {
    select.value = lang;
  }

  document.querySelectorAll<HTMLAnchorElement>('[data-lang-link]').forEach((link) => {
    const active = link.dataset.langLink === lang;
    link.setAttribute('aria-current', active ? 'true' : 'false');
  });

  if (persist) {
    try {
      window.localStorage.setItem(STORAGE_KEY, lang);
    } catch {
      // Ignore storage write errors
    }
  }

  return dict;
}
