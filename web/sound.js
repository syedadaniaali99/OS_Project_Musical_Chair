/* sound.js - a small original tune and effects, made with Web Audio */
'use strict';

const Sound = (() => {
  let ctx, timer, step = 0, next = 0, on = true;
  const hz = m => 440 * 2 ** ((m - 69) / 12);
  /* 0 = rest; one entry is an eighth note */
  const TUNE = [72, 0, 76, 79, 81, 79, 76, 0, 74, 0, 77, 81, 79, 0, 76, 0,
                72, 76, 79, 84, 81, 0, 79, 76, 74, 77, 74, 71, 72, 0, 72, 0];
  const BASS = [48, 55, 53, 55, 48, 53, 55, 48];

  function note(freq, at, len, type, vol, to) {
    if (!ctx || !on) return;
    const o = ctx.createOscillator(), g = ctx.createGain();
    o.type = type;
    o.frequency.setValueAtTime(freq, at);
    if (to) o.frequency.exponentialRampToValueAtTime(to, at + len);
    g.gain.setValueAtTime(0, at);
    g.gain.linearRampToValueAtTime(vol, at + 0.01);
    g.gain.exponentialRampToValueAtTime(0.0001, at + len);
    o.connect(g).connect(ctx.destination);
    o.start(at);
    o.stop(at + len + 0.02);
  }
  function schedule() {
    while (next < ctx.currentTime + 0.15) {
      const s = step % TUNE.length;
      if (TUNE[s]) note(hz(TUNE[s]), next, 0.22, 'triangle', 0.16);
      if (s % 4 === 0) note(hz(BASS[s / 4]), next, 0.3, 'sine', 0.2);
      if (s % 4 === 2) note(hz(BASS[(s - 2) / 4] + 12), next, 0.12, 'sine', 0.12);
      step++;
      next += 0.17;
    }
  }
  const now = () => ctx ? ctx.currentTime : 0;
  return {
    unlock() { ctx = ctx || new (window.AudioContext || window.webkitAudioContext)(); ctx.resume(); },
    toggle() { on = !on; return on; },
    play() { if (!ctx) return; clearInterval(timer); step = 0; next = now() + 0.05; timer = setInterval(schedule, 50); },
    halt(scratch) { if (timer && scratch) note(900, now(), 0.28, 'sawtooth', 0.08, 90); clearInterval(timer); timer = 0; },
    sit()   { note(520, now(), 0.12, 'sine', 0.2, 880); },
    crash() { note(220, now(), 0.35, 'square', 0.07, 70); },
    out()   { [64, 63, 62, 59].forEach((m, i) => note(hz(m), now() + i * 0.16, 0.22, 'triangle', 0.14)); },
    win()   { [72, 76, 79, 84, 79, 84, 88].forEach((m, i) => note(hz(m), now() + i * 0.12, 0.3, 'triangle', 0.17)); }
  };
})();
