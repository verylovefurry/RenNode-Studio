import { applyLanguage, detectInitialLang, isAppLang } from './i18n';
import { AppLang, TranslationDict } from './data/translations';
import { BUILD_RELEASE, ReleaseInfo, fetchLatestRelease, formatSize } from './release';
import { initAuthUi } from './auth';

type HeroNodeKey = 'scene' | 'show' | 'dialogue' | 'choice';

const NODE_READOUT_KEY: Record<HeroNodeKey, keyof TranslationDict> = {
  scene: 'nodeReadoutScene',
  show: 'nodeReadoutShow',
  dialogue: 'nodeReadoutDialogue',
  choice: 'nodeReadoutChoice',
};

let currentLang: AppLang = detectInitialLang();
let currentDict: TranslationDict = applyLanguage(currentLang, false);
let selectedHeroNode: HeroNodeKey = 'scene';
let copyTimer: number | undefined;
let lastCopyState: 'none' | 'done' | 'fail' = 'none';
let release: ReleaseInfo = BUILD_RELEASE;

/** Fills the download links, file name, size and checksum from the current release. */
function applyRelease(): void {
  const vars: Record<string, string> = { version: release.version, file: release.file, size: formatSize(release.size) };
  document.querySelectorAll<HTMLElement>('[data-i18n]').forEach((el) => {
    const template = currentDict[el.dataset.i18n as keyof TranslationDict];
    if (typeof template === 'string' && template.includes('{')) {
      el.textContent = template.replace(/\{(\w+)\}/g, (match, name: string) => vars[name] ?? match);
    }
  });
  document.querySelectorAll<HTMLAnchorElement>('a[data-release-link]').forEach((link) => {
    link.href = release.url;
  });
  document.querySelectorAll<HTMLElement>('[data-release-file]').forEach((el) => {
    el.textContent = release.file;
  });
  document.querySelectorAll<HTMLElement>('[data-release-sha]').forEach((el) => {
    el.textContent = release.sha256;
    const row = el.closest<HTMLElement>('.spec-dl__row');
    if (row) row.hidden = !release.sha256;
  });
}

async function refreshRelease(): Promise<void> {
  const latest = await fetchLatestRelease();
  if (!latest) return;
  release = latest;
  applyRelease();
}

function updateHeroReadout(): void {
  const readout = document.getElementById('hero-stage-readout');
  if (readout) {
    readout.textContent = currentDict[NODE_READOUT_KEY[selectedHeroNode]];
  }
}

function updateCopyStatus(): void {
  const status = document.getElementById('copy-sha-status');
  if (!status) return;
  if (lastCopyState === 'done') status.textContent = currentDict.copyShaDone;
  else if (lastCopyState === 'fail') status.textContent = currentDict.copyShaFail;
}

function selectHeroNode(key: HeroNodeKey): void {
  selectedHeroNode = key;
  document.querySelectorAll<HTMLButtonElement>('[data-node]').forEach((btn) => {
    const active = btn.dataset.node === key;
    btn.setAttribute('aria-pressed', active ? 'true' : 'false');
  });
  document.querySelectorAll<HTMLElement>('[data-line]').forEach((line) => {
    const active = line.dataset.line === key;
    line.classList.toggle('is-active', active);
    if (active) {
      line.setAttribute('aria-current', 'true');
    } else {
      line.removeAttribute('aria-current');
    }
  });
  updateHeroReadout();
}

function initHeroNodes(): void {
  const nodeButtons = Array.from(
    document.querySelectorAll<HTMLButtonElement>('[data-node]')
  );
  nodeButtons.forEach((btn, idx) => {
    btn.addEventListener('click', () => {
      const key = btn.dataset.node as HeroNodeKey | undefined;
      if (key) selectHeroNode(key);
    });
    btn.addEventListener('keydown', (e) => {
      if (e.key === 'ArrowDown' || e.key === 'ArrowRight') {
        e.preventDefault();
        const next = nodeButtons[(idx + 1) % nodeButtons.length];
        next.focus();
        const key = next.dataset.node as HeroNodeKey | undefined;
        if (key) selectHeroNode(key);
      } else if (e.key === 'ArrowUp' || e.key === 'ArrowLeft') {
        e.preventDefault();
        const prev =
          nodeButtons[(idx - 1 + nodeButtons.length) % nodeButtons.length];
        prev.focus();
        const key = prev.dataset.node as HeroNodeKey | undefined;
        if (key) selectHeroNode(key);
      }
    });
  });
}

function initTabSwitchers(): void {
  document.querySelectorAll<HTMLElement>('[data-switch]').forEach((root) => {
    const tabs = Array.from(
      root.querySelectorAll<HTMLButtonElement>('[role="tab"]')
    );
    const panels = Array.from(
      root.querySelectorAll<HTMLElement>('[role="tabpanel"]')
    );

    const activate = (tab: HTMLButtonElement) => {
      const targetId = tab.getAttribute('aria-controls');
      tabs.forEach((t) => {
        const selected = t === tab;
        t.setAttribute('aria-selected', selected ? 'true' : 'false');
        t.tabIndex = selected ? 0 : -1;
      });
      panels.forEach((panel) => {
        panel.hidden = panel.id !== targetId;
      });
    };

    tabs.forEach((tab, index) => {
      tab.addEventListener('click', () => activate(tab));
      tab.addEventListener('keydown', (e) => {
        if (e.key === 'ArrowRight' || e.key === 'ArrowLeft') {
          e.preventDefault();
          const dir = e.key === 'ArrowRight' ? 1 : -1;
          const next = tabs[(index + dir + tabs.length) % tabs.length];
          next.focus();
          activate(next);
        } else if (e.key === 'Home') {
          e.preventDefault();
          tabs[0].focus();
          activate(tabs[0]);
        } else if (e.key === 'End') {
          e.preventDefault();
          const last = tabs[tabs.length - 1];
          last.focus();
          activate(last);
        }
      });
    });
  });
}

function initFeatureFilter(): void {
  const buttons = Array.from(
    document.querySelectorAll<HTMLButtonElement>('[data-feature-filter]')
  );
  const doneGroup = document.getElementById('feature-group-done');
  const plannedGroup = document.getElementById('feature-group-planned');

  const applyFilter = (mode: string) => {
    buttons.forEach((btn) => {
      const active = btn.dataset.featureFilter === mode;
      btn.setAttribute('aria-pressed', active ? 'true' : 'false');
    });
    if (doneGroup) {
      doneGroup.hidden = mode === 'planned';
    }
    if (plannedGroup) {
      plannedGroup.hidden = mode === 'done';
    }
  };

  buttons.forEach((btn) => {
    btn.addEventListener('click', () => {
      applyFilter(btn.dataset.featureFilter || 'all');
    });
  });
}

function initSoonTooltip(): void {
  const soonBtn = document.querySelector<HTMLButtonElement>('.slab-nav__soon');
  if (!soonBtn) return;

  const resetTip = () => {
    soonBtn.classList.remove('is-tip-dismissed', 'is-tip-open');
  };
  soonBtn.addEventListener('pointerleave', () => soonBtn.classList.remove('is-tip-dismissed'));
  soonBtn.addEventListener('blur', resetTip);
  soonBtn.addEventListener('click', (e) => {
    e.stopPropagation();
    soonBtn.classList.remove('is-tip-dismissed');
    soonBtn.classList.toggle('is-tip-open');
  });

  document.addEventListener('click', (e) => {
    const target = e.target as Node | null;
    if (target && !soonBtn.contains(target)) {
      soonBtn.classList.remove('is-tip-open');
    }
  });

  document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape') {
      soonBtn.classList.remove('is-tip-open');
      soonBtn.classList.add('is-tip-dismissed');
    }
  });
}

function initMobileNav(): void {
  const toggle = document.getElementById('nav-toggle') as HTMLButtonElement | null;
  const nav = document.getElementById('primary-nav');
  if (!toggle || !nav) return;

  const setOpen = (open: boolean) => {
    toggle.setAttribute('aria-expanded', open ? 'true' : 'false');
    nav.classList.toggle('is-open', open);
  };

  toggle.addEventListener('click', () => {
    const isOpen = toggle.getAttribute('aria-expanded') === 'true';
    setOpen(!isOpen);
  });

  nav.querySelectorAll('a').forEach((link) => {
    link.addEventListener('click', () => setOpen(false));
  });

  document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && toggle.getAttribute('aria-expanded') === 'true') {
      setOpen(false);
      toggle.focus();
    }
  });

  document.addEventListener('click', (e) => {
    if (toggle.getAttribute('aria-expanded') !== 'true') return;
    const target = e.target as Node | null;
    if (target && !nav.contains(target) && !toggle.contains(target)) {
      setOpen(false);
    }
  });

  window.addEventListener('resize', () => {
    if (window.innerWidth > 960 && toggle.getAttribute('aria-expanded') === 'true') {
      setOpen(false);
    }
  });
}

function initCopySha(): void {
  const btn = document.getElementById('copy-sha') as HTMLButtonElement | null;
  const status = document.getElementById('copy-sha-status');
  if (!btn || !status) return;

  btn.addEventListener('click', async () => {
    try {
      await navigator.clipboard.writeText(release.sha256);
      lastCopyState = 'done';
      updateCopyStatus();
      btn.dataset.copied = 'true';
      if (copyTimer) window.clearTimeout(copyTimer);
      copyTimer = window.setTimeout(() => {
        delete btn.dataset.copied;
      }, 1800);
    } catch {
      lastCopyState = 'fail';
      updateCopyStatus();
    }
  });
}

function updateTermsLinks(lang: AppLang): void {
  document.querySelectorAll<HTMLAnchorElement>('[data-terms-link]').forEach((link) => {
    const hash = link.dataset.termsLink || 'service-terms';
    link.href = `./terms.html?lang=${encodeURIComponent(lang)}#${hash}`;
  });
}

function initLanguageControls(): void {
  const select = document.getElementById('lang-select') as HTMLSelectElement | null;
  const switchLang = (nextLang: AppLang) => {
    currentLang = nextLang;
    currentDict = applyLanguage(nextLang, true);
    applyRelease();
    updateHeroReadout();
    updateCopyStatus();
    updateTermsLinks(nextLang);
    authUi.setLang(nextLang);
    const url = new URL(window.location.href);
    url.searchParams.set('lang', nextLang);
    window.history.replaceState({}, '', url.toString());
  };

  if (select) {
    select.addEventListener('change', () => {
      const next = select.value;
      if (isAppLang(next)) {
        switchLang(next);
      }
    });
  }

  document.querySelectorAll<HTMLAnchorElement>('[data-lang-link]').forEach((link) => {
    link.addEventListener('click', (e) => {
      const target = link.dataset.langLink;
      if (target && isAppLang(target)) {
        e.preventDefault();
        switchLang(target);
      }
    });
  });
}

const authUi = initAuthUi(currentLang);
applyRelease();
void refreshRelease();
initHeroNodes();
initTabSwitchers();
initFeatureFilter();
initSoonTooltip();
initMobileNav();
initCopySha();
initLanguageControls();
updateTermsLinks(currentLang);
updateHeroReadout();
