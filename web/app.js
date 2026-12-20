/*
 * app.js - draws what the C program reports.
 * This file makes no game decisions: who sits and who is out comes only
 * from /events, which the player threads write.
 */
'use strict';

const $ = id => document.getElementById(id);
const arena = $('arena'), stage = $('stage');
const calm = matchMedia('(prefers-reduced-motion: reduce)').matches;
const START_CHAIRS = 8;

let names = ANIMALS.map(a => a.name), count = 5, favourite = -1;
let game = null;                     /* the game being shown */
const history = {};                  /* last result of each mode */

try { names = JSON.parse(localStorage.getItem('chair-names')) || names; } catch (e) { /* storage is optional */ }
if (!Array.isArray(names) || names.length !== ANIMALS.length) names = ANIMALS.map(a => a.name);

const el = (tag, cls, text) => {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text !== undefined) e.textContent = text;
  return e;
};
const post = url => fetch(url, { method: 'POST' }).catch(() => {});

/* ---------- lobby ---------- */

function drawLobby() {
  $('n').textContent = count;
  $('n-text').textContent = `players, ${count - 1} chair${count > 2 ? 's' : ''}`;
  $('less').disabled = count <= 2;
  $('more').disabled = count >= START_CHAIRS;
  if (favourite >= count) favourite = -1;
  const cast = $('cast');
  cast.replaceChildren();
  for (let i = 0; i < count; i++) {
    const box = el('div', 'pick' + (favourite === i ? ' joy' : ''));
    const b = el('button');
    b.innerHTML = animalSVG(i);
    b.setAttribute('aria-pressed', favourite === i);
    b.setAttribute('aria-label', `${names[i]} is my favourite`);
    b.onclick = () => { favourite = favourite === i ? -1 : i; drawLobby(); };
    const input = el('input');
    input.value = names[i];
    input.maxLength = 10;
    input.setAttribute('aria-label', `Name of player ${i + 1}`);
    input.oninput = () => {
      names[i] = input.value.trim() || ANIMALS[i].name;
      try { localStorage.setItem('chair-names', JSON.stringify(names)); } catch (e) { /* optional */ }
    };
    box.append(b, input);
    cast.append(box);
  }
}

function start(race) {
  Sound.unlock();
  post(`/api/start?players=${count}&race=${race}&slow=${$('slow').checked ? 1 : 0}`);
}

$('less').onclick = () => { if (count > 2) { count--; drawLobby(); } };
$('more').onclick = () => { if (count < START_CHAIRS) { count++; drawLobby(); } };
$('start').onclick = () => start(document.querySelector('[name=mode]:checked').value);
$('stop').onclick = () => post('/api/stop-music');
$('reset').onclick = () => post('/api/reset');
$('sound').onclick = e => {
  const on = Sound.toggle();
  e.target.textContent = on ? 'Sound on' : 'Sound off';
  e.target.setAttribute('aria-pressed', on);
};

/* ---------- side panel ---------- */

function setChip(p, text, cls) {
  p.chip.textContent = text;
  p.chip.className = 'chip ' + (cls || '');
}
function drawTickets() {
  if (game.race) {
    $('sem').textContent = '';
    $('tickets').replaceChildren(el('span', 'empty', 'Nobody counts the chairs in this mode.'));
    return;
  }
  $('sem').textContent = game.permits;
  const t = [];
  for (let i = 0; i < game.permitMax; i++) t.push(el('span', 'ticket' + (i < game.permits ? '' : ' used')));
  $('tickets').replaceChildren(...t);
}
function logCall(who, code) {
  const li = el('li');
  li.append(el('b', '', who), el('code', '', code));
  $('calls').prepend(li);
  while ($('calls').children.length > 30) $('calls').lastChild.remove();
}

/* Narrator: explains the concept. Detail lines wait their turn. */
let quietUntil = 0;
function say(html, important) {
  const now = performance.now();
  if (!important && now < quietUntil) return;
  quietUntil = now + (important ? 1500 : 1100);
  $('say').innerHTML = html;           /* only fixed text and escaped names */
}
const esc = s => s.replace(/[&<>"]/g, c => `&#${c.charCodeAt(0)};`);

/* ---------- arena ---------- */

function toLobby() {
  Sound.halt();
  game = null;
  stage.replaceChildren();
  arena.classList.remove('music', 'race-mode');
  $('lobby').hidden = false;
  for (const id of ['result', 'stop', 'reset', 'mode-tag']) $(id).hidden = true;
  $('say').textContent = 'Pick your players, then start the game.';
  $('sem').textContent = '';
  $('tickets').replaceChildren(el('span', 'empty', 'One ticket for each empty chair.'));
  $('jar-code').textContent = 'sem_t free_chairs';
  $('pid').textContent = '';
  $('thread-list').replaceChildren(el('p', 'empty', 'Each player becomes a real Linux thread when the game starts.'));
  $('calls').replaceChildren();
  drawLobby();
}

function newGame(n, race) {
  toLobby();
  $('lobby').hidden = true;
  $('reset').hidden = false;
  game = { n, race, round: 0, players: [], chairs: [], permits: 0, permitMax: 0, dancing: false, spin: 0, outs: [], broken: 0, joined: 0 };
  arena.classList.toggle('race-mode', race);
  $('mode-tag').hidden = false;
  $('mode-tag').textContent = race ? 'Without locks' : 'With locks';
  $('mode-tag').className = race ? 'race' : '';
  $('jar-code').textContent = race ? 'no semaphore' : 'sem_t free_chairs';
  $('thread-list').replaceChildren();

  for (let i = 0; i < n; i++) {
    const node = el('div', 'player' + (i === favourite ? ' fav' : ''));
    node.innerHTML = `<div class="tilt">${animalSVG(i)}<div class="crown">${CROWN_SVG}</div></div>`;
    const bubble = el('div', 'bubble');
    node.append(bubble, el('div', 'tag', names[i]));
    stage.append(node);

    const row = el('div', 'th');
    row.innerHTML = animalSVG(i);
    const who = el('div'), tid = el('small', '', 'starting'), chip = el('span', 'chip', 'New');
    who.append(el('b', '', names[i]), tid);
    row.append(who, chip);
    $('thread-list').append(row);

    game.players.push({ id: i, name: names[i], node, bubble, tilt: node.firstChild, row, tidNode: tid, chip, tid: 0,
      x: -80, y: 400 + i * 10, scale: 1, place: 'ring', chair: -1, angle: i / n * 2 * Math.PI, mood: '' });
  }
  for (let i = 0; i < n - 1; i++) {
    const node = el('div', 'chair');
    node.innerHTML = chairSVG(i) + `<div class="lock">${LOCK_SVG}</div><div class="num"><b>${i + 1}</b></div>`;
    stage.append(node);
    game.chairs.push({ node, sitters: [], x: 0, y: 0, placed: false });
  }
  drawTickets();
}

function mood(p, m) { p.mood = m; p.node.classList.remove('joy', 'sad', 'sleep'); if (m) p.node.classList.add(m); }
function bubble(p, text, cls) {
  p.bubble.className = 'bubble ' + (cls || '');
  p.bubble.textContent = text;
}

function targetOf(p, w, h) {
  const cx = w / 2, cy = h * 0.59, small = w < 600;
  if (p.place === 'bench') {
    const gap = Math.min((Math.min(w * 0.64, 620) - 90) / 8, 66);
    return { x: 54 + p.seat * gap, y: h * 0.175 + 34, scale: small ? 0.6 : 0.66 };
  }
  if (p.place === 'podium') return { x: cx, y: cy + 60, scale: 1.7 };
  if (p.chair >= 0 && game.chairs[p.chair]) {
    const c = game.chairs[p.chair];
    if (p.place === 'sit') {
      const k = c.sitters.indexOf(p), m = c.sitters.length;
      return { x: c.x + (k - (m - 1) / 2) * 58, y: c.y - 10 + k * 3, scale: m > 1 ? 0.84 : 0.9 };
    }
    /* standing next to the chair, on the outside of the circle */
    const dx = c.x - cx, side = dx >= 0 ? 1 : -1, crowd = game.players.filter(q => q.place === 'near' && q.chair === p.chair).indexOf(p);
    return { x: c.x + side * (small ? 42 : 70) + side * crowd * (small ? 34 : 74), y: c.y + 10 + crowd * 6, scale: 0.92 };
  }
  const a = p.angle + game.spin;
  return { x: cx + Math.cos(a) * w * 0.39, y: cy + 12 + Math.sin(a) * h * 0.215, scale: 1 };
}

let last = performance.now();
function frame(now) {
  const dt = Math.min((now - last) / 1000, 0.1);
  last = now;
  if (game) {
    const w = arena.clientWidth, h = arena.clientHeight, cx = w / 2, cy = h * 0.59;
    if (game.dancing) game.spin += dt * 0.75;
    const live = game.chairs.filter(c => !c.gone), ease = 1 - Math.exp(-dt * 7);
    live.forEach((c, i) => {
      const a = -Math.PI / 2 + (i + 0.5) / live.length * 2 * Math.PI;
      const r = live.length === 1 ? 0 : 1;
      const tx = cx + Math.cos(a) * w * 0.235 * r, ty = cy + 22 + Math.sin(a) * h * 0.115 * r;
      if (!c.placed) { c.x = tx; c.y = ty; c.placed = true; }
      c.x += (tx - c.x) * ease;
      c.y += (ty - c.y) * ease;
    });
    for (const c of game.chairs) {
      const cw = c.node.offsetWidth;
      c.node.style.transform = `translate(${c.x - cw / 2}px, ${c.y - cw * 1.4}px)`;
      c.node.style.zIndex = Math.round(c.y);
    }
    for (const p of game.players) {
      const t = targetOf(p, w, h);
      const speed = p.place === 'bench' || p.place === 'podium' ? 1 - Math.exp(-dt * 3.5) : ease;
      p.x += (t.x - p.x) * speed;
      p.y += (t.y - p.y) * speed;
      p.scale += (t.scale - p.scale) * speed;
      const pw = p.node.offsetWidth;
      const hop = calm ? 0 : p.place === 'podium' ? Math.abs(Math.sin(now / 190)) * 14
        : game.dancing && p.place === 'ring' ? Math.abs(Math.sin(now / 170 + p.id)) * 13 : 0;
      const lean = calm ? 0 : game.dancing && p.place === 'ring' ? Math.sin(now / 170 + p.id) * 9 : 0;
      p.node.style.transform = `translate(${p.x - pw / 2}px, ${p.y - pw * 1.3}px) scale(${p.scale})`;
      p.node.style.transformOrigin = '50% 100%';
      p.tilt.style.transform = `translateY(${-hop}px) rotate(${lean}deg)`;
      const c = game.chairs[p.chair];
      p.node.style.zIndex = p.place === 'podium' ? 800 : p.place === 'bench' ? 5 + p.seat
        : p.place === 'sit' && c ? Math.round(c.y) + 1 : Math.round(p.y) + (p.place === 'near' ? 40 : 0);
    }
  }
  requestAnimationFrame(frame);
}

/* ---------- events from the C program ---------- */

const ON = {
  reset() { toLobby(); },
  game_start(e) {
    newGame(e.value, e.extra === 1);
    logCall('Emcee', `pthread_create() x ${e.value}`);
    say(`The emcee calls <code>pthread_create()</code> once for each player. That makes ${e.value} real threads.`, true);
  },
  thread_start(e, p) {
    p.tid = e.tid;
    p.tidNode.textContent = `TID ${e.tid}`;
    setChip(p, 'Started', 'run');
  },
  wait(e, p) {
    const shares = p.place === 'sit' && game.chairs[p.chair].sitters.length > 1;
    if (!shares) setChip(p, 'Waiting', 'wait');
    logCall(p.name, 'pthread_cond_wait(phase_changed)');
  },
  sem_set(e) {
    game.permits = game.permitMax = e.value;
    drawTickets();
    logCall('Emcee', `sem_post(free_chairs) x ${e.value}`);
  },
  music_on(e) {
    game.round = e.value;
    game.dancing = true;
    arena.classList.add('music');
    Sound.play();
    for (const c of game.chairs) { c.sitters = []; c.node.classList.remove('broken', 'locked'); c.node.querySelector('.alarm')?.remove(); }
    game.chairs.forEach((c, i) => { if (i >= e.extra) { c.gone = true; c.node.classList.add('gone'); } });
    for (const p of game.players) if (p.place !== 'bench') {
      p.place = 'ring'; p.chair = -1; mood(p, 'joy'); bubble(p, ''); setChip(p, 'Dancing', 'run');
    }
    $('stop').hidden = false;
    logCall('Emcee', 'pthread_cond_broadcast(phase_changed)');
    say(`Round ${e.value}: <code>pthread_cond_broadcast()</code> woke every thread. ${game.players.filter(p => p.place !== 'bench').length} players, ${e.extra} chair${e.extra > 1 ? 's' : ''}. Press the button to stop the music.`, true);
  },
  music_off() {
    game.dancing = false;
    arena.classList.remove('music');
    Sound.halt(true);
    $('stop').hidden = true;
    for (const p of game.players) if (p.place === 'ring') { mood(p, ''); setChip(p, 'Running', 'run'); }
    logCall('Emcee', 'pthread_cond_broadcast(phase_changed)');
    say(game.race
      ? 'Music off! Nobody uses a lock, so two players can see the same chair empty at the same time.'
      : 'Music off! First take a ticket with <code>sem_trywait()</code>, then lock a chair before looking at it.', true);
  },
  sem_take(e, p) {
    game.permits = Math.max(0, game.permits - 1);
    drawTickets();
    bubble(p, 'Got a ticket!');
    logCall(p.name, 'sem_trywait() = 0');
  },
  sem_fail(e, p) {
    bubble(p, 'No tickets left!', 'bad');
    logCall(p.name, 'sem_trywait() = -1, EAGAIN');
    say(`The semaphore is 0, so <code>sem_trywait()</code> fails and ${esc(p.name)} has no chair.`, true);
  },
  look(e, p) {
    p.place = 'near'; p.chair = e.chair;
    bubble(p, 'Is it empty?');
    setChip(p, `Looks at ${e.chair + 1}`, 'run');
    logCall(p.name, `if (chair[${e.chair}] == EMPTY)`);
  },
  lock(e, p) {
    p.place = 'near'; p.chair = e.chair;
    game.chairs[e.chair].node.classList.add('locked');
    mood(p, '');
    bubble(p, 'Locked!');
    setChip(p, `Holds lock ${e.chair + 1}`, 'hold');
    logCall(p.name, `pthread_mutex_lock(chair[${e.chair}])`);
  },
  blocked(e, p) {
    p.place = 'near'; p.chair = e.chair;
    mood(p, 'sleep');
    bubble(p, 'Zzz...', 'wait');
    setChip(p, `Blocked on ${e.chair + 1}`, 'wait');
    logCall(p.name, `pthread_mutex_lock(chair[${e.chair}]) sleeps`);
    say(`${esc(p.name)} sleeps: another thread holds the mutex of chair ${e.chair + 1}. Only one thread can be in the critical section.`, true);
  },
  taken(e, p) {
    if (!game.race) { game.chairs[e.chair].node.classList.remove('locked'); logCall(p.name, `pthread_mutex_unlock(chair[${e.chair}])`); }
    mood(p, '');
    bubble(p, 'Taken! Next one');
    setChip(p, 'Searching', 'run');
  },
  sit(e, p) {
    const c = game.chairs[e.chair];
    c.node.classList.remove('locked');
    p.place = 'sit'; p.chair = e.chair;
    c.sitters.push(p);
    mood(p, 'joy');
    bubble(p, '');
    setChip(p, `On chair ${e.chair + 1}`, 'hold');
    logCall(p.name, game.race ? `chair[${e.chair}] = me   // no lock!` : `pthread_mutex_unlock(chair[${e.chair}])`);
    if (c.sitters.length > 1) {
      for (const q of c.sitters) { mood(q, 'sad'); setChip(q, `Shares ${e.chair + 1}`, 'bad'); }
      c.node.classList.add('broken');
      c.node.querySelector('.alarm')?.remove();
      c.node.append(el('div', 'alarm', `${c.sitters.length} on one chair!`));
      Sound.crash();
      say(`Race condition! ${c.sitters.map(q => esc(q.name)).join(' and ')} both saw chair ${e.chair + 1} empty, so both sat down.`, true);
    } else {
      Sound.sit();
    }
  },
  out(e, p) {
    p.place = 'bench'; p.chair = -1; p.seat = game.outs.length;
    game.outs.push(p);
    mood(p, 'sad');
    setTimeout(() => { bubble(p, ''); mood(p, 'joy'); }, 2600);   /* now they cheer */
    Sound.out();
    setChip(p, 'Out', 'bad');
    logCall(p.name, 'return NULL');
  },
  race(e) { logCall('Emcee', `chair[${e.chair}] holds ${e.value} players`); },
  join(e, p) {
    game.joined++;
    p.row.classList.add('ended');
    setChip(p, 'Joined');
    logCall('Emcee', `pthread_join(${p.name})`);
  },
  round_end(e) {
    const bad = game.chairs.some(c => c.sitters.length > 1);
    if (bad) game.broken++;
    const out = game.outs[game.outs.length - 1];
    if (bad) say('The emcee checks the chairs: this round is broken. The check and the sit were two separate steps.', true);
    else if (out) say(`${esc(out.name)} is out. The emcee called <code>pthread_join()</code>, so that thread is finished and cleaned up.`, true);
  },
  winner(e, p) {
    Sound.win();
    p.place = 'podium';
    p.node.classList.add('winner');
    mood(p, 'joy');
    bubble(p, '');
    confetti();
    say(`${esc(p.name)} wins! All ${game.n} threads are joined and no chair was ever shared.`, true);
    finish(p);
  },
  ruined() {
    for (const p of game.players) mood(p, 'sad');
    say('The game is ruined: there are too many broken rounds to find a fair winner.', true);
    finish(null);
  },
  abort() {}
};

function finish(winner) {
  const g = game;
  history[g.race ? 'race' : 'safe'] = { rounds: g.round, broken: g.broken, winner: winner ? winner.name : 'Nobody' };
  setTimeout(() => { if (game === g) showResult(g, winner); }, winner ? 4200 : 1800);
}

function showResult(g, winner) {
  const box = $('result');
  box.replaceChildren();
  const hero = el('div', 'hero ' + (winner ? 'joy' : 'sad'));
  hero.innerHTML = animalSVG(winner ? winner.id : 0) + (winner ? `<div class="crown">${CROWN_SVG}</div>` : '');
  box.append(hero, el('h2', '', winner ? `${winner.name} wins!` : 'Nobody wins'));
  if (winner) {
    box.append(el('p', '', `Out, in order: ${g.outs.map(p => p.name).join(', ')}.`));
    if (favourite >= 0) box.append(el('p', '', favourite === winner.id ? 'That was your favourite!' : `Your favourite, ${g.players[favourite] ? g.players[favourite].name : ''}, will try again next time.`));
  } else {
    box.append(el('p', '', 'Players shared chairs because checking a chair and sitting on it were not one atomic step. A mutex fixes this.'));
  }
  const table = el('table'), head = el('tr');
  for (const t of ['', 'Rounds', 'Broken rounds', 'Winner']) head.append(el('th', '', t));
  table.append(head);
  for (const [key, label] of [['safe', 'With locks'], ['race', 'Without locks']]) {
    const r = history[key], tr = el('tr');
    tr.append(el('td', '', label), el('td', '', r ? r.rounds : '–'),
      el('td', r ? (r.broken ? 'no' : 'ok') : '', r ? r.broken : '–'), el('td', '', r ? r.winner : 'Not played yet'));
    table.append(tr);
  }
  const go = el('div', 'go'), other = el('button', 'big', g.race ? 'Play with locks' : 'Play without locks'), back = el('button', '', 'Change players');
  other.onclick = () => start(g.race ? 0 : 1);
  back.onclick = () => post('/api/reset');
  go.append(back, other);
  box.append(table, go);
  box.hidden = false;
}

function confetti() {
  if (calm) return;
  const c = $('confetti'), x = c.getContext('2d'), w = c.width = c.clientWidth, h = c.height = c.clientHeight;
  const bits = Array.from({ length: 150 }, () => ({ x: Math.random() * w, y: -Math.random() * h, v: 130 + Math.random() * 170, r: Math.random() * 6, s: 6 + Math.random() * 8,
    c: CHAIR_COLORS[Math.floor(Math.random() * CHAIR_COLORS.length)] }));
  const t0 = performance.now();
  (function draw(now) {
    const t = (now - t0) / 1000;
    x.clearRect(0, 0, w, h);
    if (t > 6) return;
    for (const b of bits) {
      x.save();
      x.translate(b.x + Math.sin(t * 3 + b.r) * 18, b.y + b.v * t);
      x.rotate(b.r + t * 3);
      x.fillStyle = b.c;
      x.fillRect(-b.s / 2, -b.s / 4, b.s, b.s / 2);
      x.restore();
    }
    requestAnimationFrame(draw);
  })(t0);
}

/* ---------- connect ---------- */

const source = new EventSource('/events');
source.onopen = () => { $('offline').hidden = true; };
source.onerror = () => { Sound.halt(); $('offline').hidden = false; };
source.onmessage = m => {
  const e = JSON.parse(m.data);
  if (e.type !== 'reset' && e.type !== 'game_start' && !game) return;
  ON[e.type](e, game && e.player >= 0 ? game.players[e.player] : null);
};

/* What the kernel says, read from /proc/self/task by the C program. */
const KERNEL = { R: 'running', S: 'sleeping', D: 'disk wait', Z: 'ended' };
setInterval(async () => {
  if (!game) return;
  try {
    const t = await (await fetch('/api/threads')).json();
    if (!game) return;
    $('pid').textContent = `PID ${t.pid}, ${t.threads.length} threads`;
    for (const p of game.players) if (p.tid) {
      const k = t.threads.find(q => q.tid === p.tid);
      p.tidNode.textContent = `TID ${p.tid}, kernel: ${k ? KERNEL[k.state] || k.state : 'gone'}`;
    }
  } catch (e) { /* the offline card already says it */ }
}, 700);

$('bunting').innerHTML = '<svg viewBox="0 0 800 34" preserveAspectRatio="none">' +
  Array.from({ length: 20 }, (_, i) => `<path d="M${i * 40} 0h40l-20 30Z" fill="${CHAIR_COLORS[i % 7]}" stroke="#43307A" stroke-width="2"/>`).join('') + '</svg>';
toLobby();
requestAnimationFrame(frame);
