import type { TermClause, TermDocument, TermFeatureKey, TermLine } from './types';

/**
 * Single source of truth for feature visibility across all Terms documents.
 * Flip a flag to `true` ONLY when that feature is implemented and released in both app and site/server.
 */
export const RELEASED_FEATURES: Record<TermFeatureKey, boolean> = {
  core: true,
  accounts: true,
  paidLicense: false,
  archiveEncryption: false,
  creatorTools: false,
  cloudCollab: true,
  cloudBuild: false,
  localAi: false,
  assetStore: false,
};

export function isFeatureEnabled(
  requires: TermFeatureKey | undefined,
  flags: Record<TermFeatureKey, boolean> = RELEASED_FEATURES,
): boolean {
  if (!requires) return true;
  return Boolean(flags[requires]);
}

function filterLines(
  lines: TermLine[] | undefined,
  flags: Record<TermFeatureKey, boolean>,
): TermLine[] {
  if (!lines) return [];
  return lines.filter((line) => isFeatureEnabled(line.requires, flags));
}

function filterClause(
  clause: TermClause,
  flags: Record<TermFeatureKey, boolean>,
): TermClause | null {
  if (!isFeatureEnabled(clause.requires, flags)) return null;
  const paragraphs = filterLines(clause.paragraphs, flags);
  const bullets = filterLines(clause.bullets, flags);
  if (paragraphs.length === 0 && bullets.length === 0) return null;
  return {
    ...clause,
    paragraphs,
    bullets: bullets.length > 0 ? bullets : undefined,
  };
}

/**
 * Returns only documents and clauses whose feature gates are enabled.
 * Article numbers stay contiguous at render time because numbers are assigned after filtering.
 */
export function filterVisibleTerms(
  docs: TermDocument[],
  flags: Record<TermFeatureKey, boolean> = RELEASED_FEATURES,
): TermDocument[] {
  const out: TermDocument[] = [];
  for (const doc of docs) {
    if (!isFeatureEnabled(doc.requires, flags)) continue;
    const articles = doc.articles
      .map((clause) => filterClause(clause, flags))
      .filter((clause): clause is TermClause => clause !== null);
    if (articles.length === 0) continue;
    out.push({
      ...doc,
      articles,
    });
  }
  return out;
}
