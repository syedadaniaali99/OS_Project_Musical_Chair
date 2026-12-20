/* animals.js - original characters, drawn as SVG */
'use strict';

const ANIMALS = [
  { name: 'Bunny',  fur: '#FFF4F8', in: '#FFB3CB', ears: 'long' },
  { name: 'Bear',   fur: '#C98F5E', in: '#F3D3AE', ears: 'round', muzzle: 1 },
  { name: 'Kitty',  fur: '#FFB057', in: '#FFE3BD', ears: 'point', whiskers: 1 },
  { name: 'Froggy', fur: '#7ED77A', in: '#D9F7C4', ears: 'frog', wide: 1 },
  { name: 'Chick',  fur: '#FFE066', in: '#FFF6C7', ears: 'tuft', beak: 1 },
  { name: 'Piggy',  fur: '#FFB0C4', in: '#FFD7E1', ears: 'flop', snout: 1 },
  { name: 'Panda',  fur: '#FFFFFF', in: '#FFFFFF', ears: 'round', dark: '#4B4368', patch: 1 },
  { name: 'Koala',  fur: '#AEB9D6', in: '#E9EDF8', ears: 'big', nose: 1 }
];

function animalSVG(id) {
  const a = ANIMALS[id], f = a.fur, d = a.dark || f, i = a.in;
  const both = s => s + `<g transform="translate(100) scale(-1 1)">${s}</g>`;
  const ears = {
    long:  both(`<path class="ln" fill="${f}" d="M32 30C20 6 24-14 33-14S48 6 45 26Z"/><path fill="${i}" d="M35 20C29 4 30-6 34-6s7 12 6 24Z"/>`),
    round: both(`<circle class="ln" cx="25" cy="24" r="12" fill="${d}"/>` + (a.dark ? '' : `<circle cx="26" cy="25" r="6" fill="${i}"/>`)),
    point: both(`<path class="ln" fill="${f}" d="M20 38 21 5 45 21Z"/><path fill="${i}" d="M26 27 26 14 36 21Z"/>`),
    frog:  both(`<circle class="ln" cx="32" cy="20" r="13" fill="${f}"/>`),
    tuft:  `<path class="ln" fill="#FF9F45" d="M50 20C38 12 40 2 45 4 46-4 54-4 55 4 60 2 62 12 50 20Z"/>`,
    flop:  both(`<path class="ln" fill="${i}" d="M20 34C12 16 18 8 26 10S42 18 42 24Z"/>`),
    big:   both(`<circle class="ln" cx="17" cy="30" r="17" fill="${f}"/><circle cx="18" cy="31" r="10" fill="#FFD3E0"/>`)
  }[a.ears];

  const ey = a.ears === 'frog' ? 21 : 47, ex = a.ears === 'frog' ? 32 : 37;
  const eyes = `
    <g class="f-open">${both(`<circle cx="${ex}" cy="${ey}" r="5.6" fill="#43307A"/><circle cx="${ex + 2}" cy="${ey - 2}" r="2" fill="#fff"/>`)}</g>
    <g class="f-joy ln" fill="none">${both(`<path d="M${ex - 6} ${ey + 2}q6-8 12 0"/>`)}</g>
    <g class="f-sleep ln" fill="none">${both(`<path d="M${ex - 6} ${ey - 1}q6 6 12 0"/>`)}</g>
    <g class="f-sad">${both(`<circle cx="${ex}" cy="${ey}" r="5" fill="#43307A"/><path class="ln" fill="none" d="M${ex - 7} ${ey - 8}l10-4"/><path fill="#6EC5FF" d="M${ex - 3} ${ey + 8}q-5 8 0 9 5-1 0-9Z"/>`)}</g>`;

  let nose = `<ellipse cx="50" cy="55" rx="3.6" ry="2.7" fill="#43307A"/>`;
  if (a.beak)   nose = `<path class="ln" fill="#FF9F45" d="M42 54 50 49 58 54 50 62Z"/>`;
  if (a.snout)  nose = `<ellipse class="ln" cx="50" cy="57" rx="11" ry="8" fill="#FF8FAE"/><circle cx="46" cy="57" r="2" fill="#43307A"/><circle cx="54" cy="57" r="2" fill="#43307A"/>`;
  if (a.nose)   nose = `<ellipse cx="50" cy="53" rx="6" ry="8" fill="#43307A"/>`;
  if (a.wide)   nose = '';
  const my = a.wide ? 50 : a.snout || a.nose ? 68 : 61, mw = a.wide ? 13 : 6;
  const mouth = a.beak ? '' : `
    <path class="f-smile ln" fill="none" d="M${50 - mw} ${my}q${mw} ${mw} ${2 * mw} 0"/>
    <path class="f-frown ln" fill="none" d="M${50 - mw} ${my + 5}q${mw} -${mw} ${2 * mw} 0"/>`;

  return `<svg viewBox="-4 -18 108 140" class="animal">
    ${both(`<ellipse class="ln" cx="38" cy="114" rx="10" ry="6" fill="${d}"/>`)}
    ${both(`<path class="ln arm" fill="${d}" d="M27 86C14 84 8 92 12 98S26 102 31 96Z"/>`)}
    <ellipse class="ln" cx="50" cy="93" rx="25" ry="21" fill="${f}"/><ellipse cx="50" cy="96" rx="15" ry="14" fill="${i}"/>
    ${ears}
    <path class="ln" fill="${f}" d="M50 17C76 17 87 32 87 50S74 80 50 80 13 68 13 50 24 17 50 17Z"/>
    ${a.ears === 'frog' ? both(`<circle cx="32" cy="21" r="10" fill="#fff"/>`) : ''}
    ${a.patch ? both(`<ellipse cx="36" cy="47" rx="10" ry="12" fill="#CFC8E6" transform="rotate(20 36 47)"/>`) : ''}
    ${a.muzzle ? `<ellipse cx="50" cy="60" rx="15" ry="11" fill="${i}"/>` : ''}
    ${a.whiskers ? both(`<path class="ln thin" fill="none" d="M24 57 8 54M24 62 9 65"/>`) : ''}
    ${both(`<ellipse cx="25" cy="59" rx="6" ry="4" fill="#FF7FA8" opacity=".55"/>`)}
    ${eyes}${nose}${mouth}</svg>`;
}

const CHAIR_COLORS = ['#FF7F7F', '#6EC5FF', '#FFC94D', '#6FD8A8', '#C39BFF', '#FF9F6B', '#FF8CC6'];

function chairSVG(i) {
  const c = CHAIR_COLORS[i % CHAIR_COLORS.length];
  return `<svg viewBox="0 0 80 112"><path class="ln" fill="${c}" d="M16 98V72h10v26ZM54 98V72h10v26Z"/>
    <path class="ln" fill="${c}" d="M12 66V22C12 6 24 3 40 3s28 3 28 19v44Z"/>
    <path fill="#fff" opacity=".85" d="M40 42C22 30 30 17 40 25 50 17 58 30 40 42Z"/>
    <rect class="ln" x="6" y="62" width="68" height="17" rx="8.5" fill="${c}"/><rect x="12" y="65" width="56" height="5" rx="2.5" fill="#fff" opacity=".45"/></svg>`;
}

const LOCK_SVG = `<svg viewBox="0 0 40 46"><path class="shackle" d="M11 22V14a9 9 0 0 1 18 0v8" fill="none" stroke="#43307A" stroke-width="5"/>
  <rect x="5" y="20" width="30" height="23" rx="7" class="ln" fill="#FFD65A"/><circle cx="20" cy="31" r="3.6" fill="#43307A"/></svg>`;

const CROWN_SVG = `<svg viewBox="0 0 60 40"><path class="ln" fill="#FFD65A" d="M6 36 3 10 18 20 30 3 42 20 57 10 54 36Z"/><circle cx="30" cy="27" r="4" fill="#FF5C8A"/></svg>`;
