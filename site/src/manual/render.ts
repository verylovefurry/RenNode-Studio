import { SHOTS } from './shots';

/** Small HTML builders used by the manual content. All content is authored here, never user input. */

export const ui = (label: string): string => `<span class="ui">${label}</span>`;

export const keys = (...names: string[]): string => names.map((n) => `<kbd>${n}</kbd>`).join('<span class="kbd-plus">+</span>');

export const p = (text: string): string => `<p>${text}</p>`;

export const h2 = (text: string): string => `<h2>${text}</h2>`;

export const steps = (items: string[]): string =>
  `<ol class="steps">${items.map((item) => `<li>${item}</li>`).join('')}</ol>`;

export const bullets = (items: string[]): string =>
  `<ul class="bullets">${items.map((item) => `<li>${item}</li>`).join('')}</ul>`;

/** A term/description list, for explaining each field of a panel. */
export const fields = (rows: [string, string][]): string =>
  `<dl class="fields">${rows.map(([term, desc]) => `<div class="fields__row"><dt>${term}</dt><dd>${desc}</dd></div>`).join('')}</dl>`;

const callout = (kind: 'note' | 'warn' | 'tip', label: string, text: string): string =>
  `<aside class="callout callout--${kind}"><p class="callout__label">${label}</p><p>${text}</p></aside>`;

export const note = (text: string): string => callout('note', '알아두기', text);
export const warn = (text: string): string => callout('warn', '주의', text);
export const tip = (text: string): string => callout('tip', '도움말', text);

/**
 * A screenshot with numbered highlight boxes. `legend[i]` explains box i + 1;
 * the numbers on the picture and in the list match.
 */
export function fig(id: string, caption: string, legend: string[] = []): string {
  const shot = SHOTS[id];
  if (!shot) throw new Error(`Unknown screenshot: ${id}`);
  if (legend.length && legend.length !== shot.marks.length) {
    throw new Error(`Screenshot ${id} has ${shot.marks.length} marks but ${legend.length} legend items`);
  }
  const marks = shot.marks
    .map(
      ([x, y, w, h], i) =>
        `<span class="shot__mark" style="left:${x}%;top:${y}%;width:${w}%;height:${h}%"><span class="shot__num">${i + 1}</span></span>`
    )
    .join('');
  const narrow = shot.w < 700 ? ' shot--narrow' : '';
  const list = legend.length
    ? `<ol class="shot__legend">${legend.map((item, i) => `<li><span class="shot__key">${i + 1}</span><span>${item}</span></li>`).join('')}</ol>`
    : '';
  return `<figure class="shot${narrow}" style="--shot-w:${shot.w}px">
  <button class="shot__frame" type="button" aria-label="${caption} 크게 보기">
    <img src="./manual/img/${shot.src}" width="${shot.w}" height="${shot.h}" alt="${caption}" loading="lazy" decoding="async" />${marks}
  </button>
  <figcaption><span class="shot__caption">${caption}</span>${list}</figcaption>
</figure>`;
}
