import type { AppLang } from '../data/translations';

/**
 * Feature gates controlling which Terms documents and clauses are visible.
 * Keep unimplemented features `false` until both the app and server ship them.
 */
export type TermFeatureKey =
  | 'core'
  | 'accounts'
  | 'paidLicense'
  | 'archiveEncryption'
  | 'creatorTools'
  | 'cloudCollab'
  | 'cloudBuild'
  | 'localAi'
  | 'assetStore';

export interface TermLine {
  text: string;
  requires?: TermFeatureKey;
}

export interface TermClause {
  id: string;
  /** Un-numbered clause title; the renderer numbers visible articles dynamically. */
  title: string;
  requires?: TermFeatureKey;
  paragraphs: TermLine[];
  bullets?: TermLine[];
}

export interface TermDocument {
  id: string;
  shortTitle: string;
  title: string;
  effectiveDate: string;
  summary: string;
  requires?: TermFeatureKey;
  articles: TermClause[];
}

export interface TermsUiCopy {
  htmlLang: string;
  pageTitle: string;
  pageDesc: string;
  skipToContent: string;
  navAriaLabel: string;
  homeAriaLabel: string;
  langSelectAria: string;
  menuToggleAria: string;
  navProduct: string;
  navDownload: string;
  navPricing: string;
  navManual: string;
  navTerms: string;
  tocToggleLabel: string;
  tocHeading: string;
  tocDocsLabel: string;
  tocArticlesLabel: string;
  docCountLabel: string;
  effectiveLabel: string;
  printBtn: string;
  governingNotice: string;
  featureScopeNote: string;
  footerLangsAria: string;
  footerNote: string;
  footerContact: string;
  footerSdkNote: string;
  backToTop: string;
}

export interface TermsLocaleBundle {
  ui: TermsUiCopy;
  docs: TermDocument[];
}

export function formatArticleHeading(lang: AppLang, oneBasedIndex: number, title: string): string {
  switch (lang) {
    case 'ko':
      return `제${oneBasedIndex}조 (${title})`;
    case 'en':
      return `Article ${oneBasedIndex}. ${title}`;
    case 'ja':
      return `第${oneBasedIndex}条（${title}）`;
    case 'zh-Hans':
      return `第${oneBasedIndex}条（${title}）`;
    case 'zh-Hant':
      return `第${oneBasedIndex}條（${title}）`;
  }
}
