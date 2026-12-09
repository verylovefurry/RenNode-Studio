import { ASSETS, ANDROID, EXPORT, GUI, HELP, SETTINGS } from './content-more';
import { CHAPTER, PROJECT, START } from './content-basics';
import { EDITOR, NODES } from './content-editor';
import type { Group, Topic } from './types';

const GROUPS: Group[] = [START, PROJECT, CHAPTER, EDITOR, NODES, ASSETS, GUI, SETTINGS, EXPORT, ANDROID, HELP];

interface Entry {
  group: Group;
  topic: Topic;
  index: number;
}

const ENTRIES: Entry[] = GROUPS.flatMap((group) => group.topics.map((topic) => ({ group, topic, index: 0 }))).map(
  (entry, index) => ({ ...entry, index })
);

const hashOf = (e: Entry): string => `#${e.group.id}/${e.topic.id}`;

const $ = <T extends HTMLElement>(id: string): T => {
  const el = document.getElementById(id);
  if (!el) throw new Error(`Missing #${id}`);
  return el as T;
};

const doc = $<HTMLElement>('doc');
const tocNav = $<HTMLElement>('toc-nav');
const tocToggle = $<HTMLButtonElement>('toc-toggle');
const tocPanel = $<HTMLElement>('toc-panel');
const tocCurrent = $<HTMLElement>('toc-current');
const zoom = $<HTMLDialogElement>('zoom');
const zoomStage = $<HTMLElement>('zoom-stage');
const zoomCaption = $<HTMLElement>('zoom-caption');

const narrow = window.matchMedia('(max-width: 60rem)');

/* ------------------------------------------------------------------ table of contents */

function buildToc(): void {
  const list = document.createElement('ol');
  list.className = 'toc__groups';
  GROUPS.forEach((group, gi) => {
    const item = document.createElement('li');
    item.className = 'toc__group';
    item.dataset.group = group.id;

    const head = document.createElement('button');
    head.type = 'button';
    head.className = 'toc__group-btn';
    head.id = `toc-g-${group.id}`;
    head.setAttribute('aria-expanded', 'false');
    head.setAttribute('aria-controls', `toc-t-${group.id}`);
    head.innerHTML = `<span class="toc__num">${String(gi + 1).padStart(2, '0')}</span><span class="toc__group-title">${group.title}</span><span class="toc__sign" aria-hidden="true"></span>`;
    head.addEventListener('click', () => setGroupOpen(item, head.getAttribute('aria-expanded') !== 'true'));

    const topics = document.createElement('ul');
    topics.className = 'toc__topics';
    topics.id = `toc-t-${group.id}`;
    topics.hidden = true;
    group.topics.forEach((topic) => {
      const li = document.createElement('li');
      const link = document.createElement('a');
      link.className = 'toc__link';
      link.href = `#${group.id}/${topic.id}`;
      link.textContent = topic.title;
      li.append(link);
      topics.append(li);
    });

    item.append(head, topics);
    list.append(item);
  });
  tocNav.append(list);
}

function setGroupOpen(item: HTMLElement, open: boolean): void {
  const head = item.querySelector<HTMLButtonElement>('.toc__group-btn');
  const topics = item.querySelector<HTMLElement>('.toc__topics');
  if (!head || !topics) return;
  head.setAttribute('aria-expanded', String(open));
  topics.hidden = !open;
  item.classList.toggle('is-open', open);
}

function syncToc(entry: Entry): void {
  tocNav.querySelectorAll<HTMLElement>('.toc__group').forEach((item) => {
    const active = item.dataset.group === entry.group.id;
    item.classList.toggle('is-active', active);
    setGroupOpen(item, active);
  });
  const href = hashOf(entry);
  tocNav.querySelectorAll<HTMLAnchorElement>('.toc__link').forEach((link) => {
    if (link.getAttribute('href') === href) link.setAttribute('aria-current', 'page');
    else link.removeAttribute('aria-current');
  });
  tocCurrent.textContent = `${entry.group.title} · ${entry.topic.title}`;
}

function setTocOpen(open: boolean): void {
  tocToggle.setAttribute('aria-expanded', String(open));
  tocPanel.classList.toggle('is-open', open);
}

/* ------------------------------------------------------------------ document */

function pager(entry: Entry): string {
  const prev = ENTRIES[entry.index - 1];
  const next = ENTRIES[entry.index + 1];
  const cell = (e: Entry | undefined, dir: 'prev' | 'next'): string =>
    e
      ? `<a class="pager__link pager__link--${dir}" href="${hashOf(e)}"><span class="pager__dir">${dir === 'prev' ? '이전' : '다음'}</span><span class="pager__title">${e.topic.title}</span><span class="pager__group">${e.group.title}</span></a>`
      : '<span class="pager__spacer"></span>';
  return `<nav class="pager" aria-label="이전 주제와 다음 주제">${cell(prev, 'prev')}${cell(next, 'next')}</nav>`;
}

function render(entry: Entry, moveFocus: boolean): void {
  const { group, topic } = entry;
  const total = group.topics.length;
  const pos = group.topics.indexOf(topic) + 1;
  doc.innerHTML = `
    <header class="doc__head">
      <p class="doc__crumb"><span>${group.title}</span><span class="doc__count">${pos} / ${total}</span></p>
      <h1 id="doc-title">${topic.title}</h1>
      <p class="doc__lead">${topic.lead}</p>
    </header>
    <div class="doc__body">${topic.body}</div>
    ${pager(entry)}`;
  document.title = `${topic.title} - RenNode Studio 사용 설명서`;
  syncToc(entry);
  if (moveFocus) {
    window.scrollTo({ top: 0, behavior: 'auto' });
    doc.focus({ preventScroll: true });
  }
}

function entryFromHash(): Entry | undefined {
  const [gid, tid] = decodeURIComponent(location.hash.slice(1)).split('/');
  return ENTRIES.find((e) => e.group.id === gid && e.topic.id === tid) ?? ENTRIES.find((e) => e.group.id === gid);
}

function route(moveFocus: boolean): void {
  const entry = entryFromHash() ?? ENTRIES[0];
  if (location.hash !== hashOf(entry)) history.replaceState(null, '', hashOf(entry));
  render(entry, moveFocus);
}

/* ------------------------------------------------------------------ zoom */

function openZoom(frame: HTMLElement): void {
  const figure = frame.closest('figure');
  const clone = frame.cloneNode(true) as HTMLElement;
  const shot = document.createElement('div');
  shot.className = 'zoom__shot';
  shot.style.setProperty('--shot-w', figure?.style.getPropertyValue('--shot-w') ?? '');
  shot.append(...Array.from(clone.childNodes));
  shot.querySelector('img')?.removeAttribute('loading');
  zoomStage.replaceChildren(shot);
  zoomCaption.textContent = figure?.querySelector('.shot__caption')?.textContent ?? '';
  zoom.showModal();
}

/* ------------------------------------------------------------------ wiring */

function init(): void {
  buildToc();
  route(false);

  window.addEventListener('hashchange', () => {
    route(true);
    if (narrow.matches) setTocOpen(false);
  });

  tocToggle.addEventListener('click', () => setTocOpen(tocToggle.getAttribute('aria-expanded') !== 'true'));

  doc.addEventListener('click', (event) => {
    const frame = (event.target as HTMLElement).closest<HTMLElement>('.shot__frame');
    if (frame) openZoom(frame);
  });

  $<HTMLButtonElement>('zoom-close').addEventListener('click', () => zoom.close());
  zoom.addEventListener('click', (event) => {
    if (event.target === zoom || event.target === zoomStage) zoom.close();
  });
  zoom.addEventListener('close', () => zoomStage.replaceChildren());

  // Site navigation (mobile hamburger), same behaviour as the landing page.
  const navToggle = $<HTMLButtonElement>('nav-toggle');
  const navLinks = $<HTMLElement>('primary-nav');
  navToggle.addEventListener('click', () => {
    const open = navToggle.getAttribute('aria-expanded') !== 'true';
    navToggle.setAttribute('aria-expanded', String(open));
    navToggle.setAttribute('aria-label', open ? '메뉴 닫기' : '메뉴 열기');
    navLinks.classList.toggle('is-open', open);
  });

  document.addEventListener('keydown', (event) => {
    if (event.key !== 'Escape' || zoom.open) return;
    if (tocToggle.getAttribute('aria-expanded') === 'true') {
      setTocOpen(false);
      tocToggle.focus();
    }
  });
}

init();
