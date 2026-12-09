import { RELEASE_SNAPSHOT } from './data/release';

/** The installer offered on the download section, taken from the latest GitHub release. */
export interface ReleaseInfo {
  version: string;
  file: string;
  url: string;
  size: number;
  sha256: string;
}

export const RELEASES_PAGE = 'https://github.com/verylovefurry/RenNode-Studio/releases/latest';

/** Same-origin endpoint: nginx proxies and caches the GitHub "latest release" API. */
const LATEST_ENDPOINT = './api/release/latest';

const INSTALLER = /^RenNodeStudio-Setup-.*\.exe$/i;

interface GithubAsset {
  name?: unknown;
  size?: unknown;
  digest?: unknown;
  browser_download_url?: unknown;
}

const isGithubUrl = (value: string): boolean => {
  try {
    const url = new URL(value);
    return url.protocol === 'https:' && (url.hostname === 'github.com' || url.hostname.endsWith('.githubusercontent.com'));
  } catch {
    return false;
  }
};

/** Turns a GitHub release API response into ReleaseInfo, or null when it has no usable installer. */
export function parseRelease(json: unknown): ReleaseInfo | null {
  if (!json || typeof json !== 'object') return null;
  const data = json as { tag_name?: unknown; assets?: unknown };
  if (typeof data.tag_name !== 'string' || !Array.isArray(data.assets)) return null;

  const asset = (data.assets as GithubAsset[]).find((a) => typeof a.name === 'string' && INSTALLER.test(a.name));
  if (!asset || typeof asset.name !== 'string' || typeof asset.browser_download_url !== 'string') return null;
  if (!isGithubUrl(asset.browser_download_url)) return null;

  const digest = typeof asset.digest === 'string' ? asset.digest : '';
  const sha256 = digest.startsWith('sha256:') ? digest.slice(7).toUpperCase() : '';

  return {
    version: data.tag_name.replace(/^v/i, ''),
    file: asset.name,
    url: asset.browser_download_url,
    size: typeof asset.size === 'number' ? asset.size : 0,
    sha256: /^[0-9A-F]{64}$/.test(sha256) ? sha256 : '',
  };
}

export function formatSize(bytes: number): string {
  return bytes > 0 ? `${(bytes / (1024 * 1024)).toFixed(2)} MB` : '';
}

/** Release known at build time; shown until (or instead of, if it fails) the live lookup. */
export const BUILD_RELEASE: ReleaseInfo = RELEASE_SNAPSHOT;

export async function fetchLatestRelease(): Promise<ReleaseInfo | null> {
  const controller = new AbortController();
  const timer = window.setTimeout(() => controller.abort(), 6000);
  try {
    const res = await fetch(LATEST_ENDPOINT, { headers: { Accept: 'application/json' }, signal: controller.signal });
    if (!res.ok) return null;
    return parseRelease(await res.json());
  } catch {
    return null;
  } finally {
    window.clearTimeout(timer);
  }
}
