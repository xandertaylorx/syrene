import { PARAMS, PRESETS } from './params.js';
import { TRACE } from './trace.js';
import { Orb } from './orb.js';

const $ = (s, r = document) => r.querySelector(s), $$ = (s, r = document) => [...r.querySelectorAll(s)];
const clamp = (x, a, b) => Math.min(b, Math.max(a, x));
const NOTES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const el = (tag, attrs = {}, html = '') => { const e = document.createElement(tag); for (const k in attrs) e.setAttribute(k, attrs[k]); e.innerHTML = html; return e; };

// ---------------------------------------------------------------- parameters
const P = Object.fromEntries(PARAMS.map((p, i) => [p.id, { ...p, i }]));
const values = Float32Array.from(PARAMS, p => p.def);
const listeners = new Set();
let presetName = '', chipOn = null, stale = true;
const get = id => values[P[id].i];
function set(id, v, quiet) { const p = P[id]; values[p.i] = p.type === 'float' ? clamp(v, p.lo, p.hi) : v; stale = true; if (!quiet) changed(); }
function changed() { for (const f of listeners) f(); }
const skew = p => p.mid ? Math.log(.5) / Math.log((p.mid - p.lo) / (p.hi - p.lo)) : 1;
const toNorm = p => p.type === 'choice' ? values[p.i] / (p.items.length - 1) : ((values[p.i] - p.lo) / (p.hi - p.lo)) ** skew(p);
const fromNorm = (p, n) => p.type === 'choice' ? Math.round(n * (p.items.length - 1)) : p.lo + (p.hi - p.lo) * n ** (1 / skew(p));
function text(p) {
  const v = values[p.i], sign = x => (x > .0001 ? '+' : '') + (Math.abs(x) < .05 ? 0 : x).toFixed(1);
  if (p.type === 'choice') return p.items[v];
  return { pct: () => Math.round(v * 100) + '%', dB: () => sign(v) + ' dB', dBs: () => sign(v) + ' dB', ms: () => Math.round(v) + ' ms', sec: () => v.toFixed(v < 10 ? 2 : 1) + ' s',
    hz: () => v < 20.5 ? 'Off' : Math.round(v) + ' Hz', semi: () => sign(v) + ' st', cents: () => Math.round(v) + ' ct' }[p.unit]();
}
const KEEP = new Set(['bypass', 'wet_only', 'latency', 'in_gain', 'out_gain', 'tune_key', 'tune_scale']);
function apply(vals, name, chip = null) {
  for (const p of PARAMS) if (!KEEP.has(p.id)) set(p.id, vals[p.id] ?? p.def, true);
  set('bypass', 0, true);
  presetName = name; chipOn = chip; changed();
}
const preset = name => PRESETS.find(p => p.name === name);
const loadPreset = name => apply(preset(name).values, name, name);

// ---------------------------------------------------------------- the plugin panel
const MODULES = [
  { name: 'Tune', on: 'tune_on', hero: 'tune_amount', label: 'Tune Amount', knobs: [['tune_speed', 'Retune'], ['tune_human', 'Humanize'], ['tune_formant', 'Formant'], ['tune_pitch', 'Pitch']] },
  { name: 'Layers', on: 'lay_on', hero: 'lay_level', label: 'Harmony', mode: 'lay_mode', knobs: [['lay_double', 'Double'], ['lay_detune', 'Detune'], ['lay_spread', 'Spread'], ['lay_formant', 'Formant']] },
  { name: 'Dynamics', on: 'dyn_on', hero: 'dyn_comp', label: 'Compress', mode: 'dyn_mode', knobs: [['dyn_gate', 'Gate'], ['dyn_deess', 'De-Ess'], ['dyn_lowcut', 'Low Cut'], ['dyn_blend', 'Blend']] },
  { name: 'Warmth', on: 'warm_on', hero: 'warm_drive', label: 'Warmth', mode: 'warm_mode', knobs: [['warm_body', 'Body'], ['warm_clarity', 'Clarity'], ['warm_presence', 'Presence'], ['warm_air', 'Air']] },
  { name: 'Echo', on: 'echo_on', hero: 'echo_mix', label: 'Echo Mix', mode: 'echo_mode', knobs: [['echo_time', 'Time'], ['echo_fb', 'Feedback'], ['echo_tone', 'Tone'], ['echo_duck', 'Duck']] },
  { name: 'Reverb', on: 'rev_on', hero: 'rev_mix', label: 'Reverb Mix', mode: 'rev_mode', knobs: [['rev_decay', 'Decay'], ['rev_pre', 'Pre-Delay'], ['rev_tone', 'Tone'], ['rev_duck', 'Duck']] },
];
const panel = $('.panel');
const A0 = -2.356, A1 = 2.356;
const pt = (c, r, a) => `${(c + r * Math.sin(a)).toFixed(2)} ${(c - r * Math.cos(a)).toFixed(2)}`;
const arc = (c, r, a, b) => `M${pt(c, r, a)}A${r} ${r} 0 ${b - a > Math.PI ? 1 : 0} 1 ${pt(c, r, b)}`;
const glow = w => `<g class="glow"><path stroke="#6cc4f5" stroke-opacity=".05" stroke-width="${w * 6}"/><path stroke="#6cc4f5" stroke-opacity=".11" stroke-width="${w * 3.4}"/><path stroke="#6cc4f5" stroke-opacity=".24" stroke-width="${w * 1.9}"/><path stroke="#a6ddfa" stroke-width="${w}"/></g>`;
function place(e, x, y, w, h) { const u = n => `calc(var(--u)*${n})`; Object.assign(e.style, { left: u(x), top: u(y), width: u(w), height: u(h) }); panel.append(e); return e; }

/** The wordmark, stroke for stroke as the plugin draws it. */
function wordmark(colour) {
  const L = { S: ['1,0 .2,0 0,.14 0,.36 .2,.5 .8,.5 1,.64 1,.86 .8,1 0,1'], Y: ['0,0 .5,.52 1,0', '.5,.52 .5,1'], R: ['0,1 0,0 .8,0 1,.14 1,.42 .8,.56 .28,.56', '.58,.56 1,1'], E: ['0,0 1,0', '0,.5 .86,.5', '0,1 1,1'], N: ['0,1 0,0 1,1 1,0'] };
  let x = 0, d = '';
  for (const ch of 'SYRENE') { for (const s of L[ch]) d += 'M' + s.split(' ').map(q => { const [a, b] = q.split(',').map(Number); return `${(x + a * 12.5).toFixed(2)} ${(b * 15).toFixed(2)}`; }).join('L'); x += 23; }
  return `<path d="${d}" fill="none" stroke="${colour}" stroke-width="1.9" stroke-linejoin="round"/>`;
}
$('.mark').innerHTML = `<svg viewBox="-1 -1 129.5 17" aria-hidden="true">${wordmark('#f0f6fc')}</svg>`;

const disc = (r, a, b, i, t = .5) => `<linearGradient id="d${i}" gradientUnits="userSpaceOnUse" x1="${220 - r * t}" y1="${226 - r}" x2="${220 + r * t}" y2="${226 + r}"><stop stop-color="${a}"/><stop offset="1" stop-color="${b}"/></linearGradient><circle cx="220" cy="226" r="${r}" fill="url(#d${i})"/>`;
const screw = ([x, y]) => `<circle cx="${x}" cy="${y}" r="6.1" fill="#000" fill-opacity=".7"/><circle cx="${x}" cy="${y}" r="4.5" fill="url(#sc)"/><circle cx="${x}" cy="${y}" r="1.9" fill="#000" fill-opacity=".65"/>`;
const bg = el('div', { class: 'bg' }, `<svg viewBox="0 0 440 764" width="100%" height="100%" aria-hidden="true">
<defs><radialGradient id="sh"><stop stop-opacity=".85"/><stop offset="1" stop-opacity="0"/></radialGradient><linearGradient id="sc" x2="1" y2="1"><stop stop-color="#6a6e76"/><stop offset="1" stop-color="#1b1d20"/></linearGradient>
<linearGradient id="lo" x2="0" y2="1"><stop stop-opacity=".2"/><stop offset="1" stop-opacity=".07"/></linearGradient></defs>
<path d="M0 396Q220 434 440 396V764H0Z" fill="url(#lo)"/><path d="M0 396Q220 434 440 396" fill="none" stroke="#000" stroke-opacity=".75" stroke-width="1.4"/><path d="M0 397.5Q220 435.5 440 397.5" fill="none" stroke="#fff" stroke-opacity=".075"/>
<circle cx="220" cy="238" r="158" fill="url(#sh)"/>${[[124, '#4a4d54', '#090a0b'], [122.6, '#26282c', '#0d0e10'], [114, '#0a0b0c', '#24262a'], [112.8, '#131417', '#0c0d0f'], [98, '#050607', '#2a2d32'], [96.8, '#0b0c0e', '#060708']].map((d, i) => disc(...d, i)).join('')}
<path d="${arc(226, 108, A0, A1)}" transform="translate(-6 0)" fill="none" stroke="#1f2226" stroke-width="2" stroke-linecap="round"/>
${[[20, 20], [420, 20], [20, 744], [420, 744]].map(screw).join('')}<g transform="translate(156.25 27)"><g transform="translate(0 1.2)" opacity=".8">${wordmark('#000')}</g>${wordmark('#d3d7dc')}</g></svg>`);
panel.append(bg);

/** A dial bound to whichever parameter the open module needs. */
class Dial {
  constructor(x, y, size, hero) {
    this.hero = hero;
    const c = size / 2, R = hero ? 108 : c - 7, cap = R * .74;
    Object.assign(this, { c, R });
    const g = (id, a, b) => `<linearGradient id="${id}" x2="0" y2="1"><stop stop-color="${a}"/><stop offset="1" stop-color="${b}"/></linearGradient>`;
    this.e = place(el('div', { class: 'dial', role: 'slider', tabindex: 0 }, `<svg viewBox="0 0 ${size} ${size}" aria-hidden="true">${hero ? glow(2.4) + '<defs><radialGradient id="hl"><stop stop-color="#d6f1ff" stop-opacity=".75"/><stop offset="1" stop-color="#d6f1ff" stop-opacity="0"/></radialGradient></defs><circle class="halo" r="11" fill="url(#hl)"/><circle class="tip" r="2.8" fill="#fff"/>'
      : `<defs>${g('k1', '#4c5058', '#0a0b0d') + g('k2', '#2c2f35', '#121316') + g('k3', '#1b1d21', '#2a2d33') + g('k4', '#3a3e45', '#191b1f')}</defs><path d="${arc(c, R, A0, A1)}" fill="none" stroke="#24272c" stroke-width="1.6" stroke-linecap="round"/>${glow(1.8)}
      <circle cx="${c}" cy="${c + 5}" r="${cap * 1.4}" fill="url(#sh)" opacity=".8"/>${[[cap, 1], [cap - 1.2, 2], [cap * .74, 3], [cap * .7, 4]].map(([r, i]) => `<circle cx="${c}" cy="${c}" r="${r}" fill="url(#k${i})"/>`).join('')}<circle class="tip" r="1.7" fill="#d6f1ff"/>`}</svg>`), x - c, y - c, size, size);
    this.label = place(el('div', { class: 'caps label' }), x - 80, hero ? 366 : y + c + 5, 160, 14);
    this.arcs = $$('.glow path', this.e); this.tips = $$('.tip,.halo', this.e);
    this.tipR = hero ? R : cap * .87;
    const e = this.e;
    let from = null;
    e.addEventListener('pointerdown', v => { if (v.button) return; e.setPointerCapture(v.pointerId); from = [v.clientX, v.clientY]; this.acc = toNorm(this.p); this.held = true; this.show(); });
    e.addEventListener('pointermove', v => {
      if (!from) return;
      const d = (v.clientX - from[0]) - (v.clientY - from[1]); from = [v.clientX, v.clientY];
      this.acc = clamp(this.acc + d / (hero ? 260 : 190) * (v.shiftKey ? .15 : 1), 0, 1);
      this.edit(fromNorm(this.p, this.acc));
    });
    const end = () => { from = null; this.held = false; this.show(); };
    e.addEventListener('pointerup', end); e.addEventListener('pointercancel', end);
    e.addEventListener('dblclick', () => this.edit(this.p.def));
    e.addEventListener('pointerenter', v => { this.over = v.pointerType === 'mouse'; this.show(); }); e.addEventListener('pointerleave', () => { this.over = false; this.show(); });
    e.addEventListener('focus', () => { this.focus = e.matches(':focus-visible'); this.show(); }); e.addEventListener('blur', () => { this.focus = false; this.show(); });
    e.addEventListener('keydown', v => {
      const step = this.p.type === 'choice' ? 1 / (this.p.items.length - 1) : v.shiftKey ? .005 : .02;
      const to = { ArrowUp: step, ArrowRight: step, ArrowDown: -step, ArrowLeft: -step, PageUp: .1, PageDown: -.1, Home: -1, End: 1 }[v.key];
      if (to) { v.preventDefault(); this.edit(fromNorm(this.p, clamp(toNorm(this.p) + to, 0, 1))); }
    });
  }
  edit(v) { chipOn = null; set(this.p.id, v); }
  attach(id, name, on) { this.p = P[id]; this.name = name; this.e.classList.toggle('off', !on); this.e.setAttribute('aria-label', name); this.draw(); }
  draw() {
    const n = toNorm(this.p), a = A0 + (A1 - A0) * n, mid = !this.hero && this.p.lo < 0 && this.p.hi > 0 ? 0 : A0, { c, R } = this;
    const d = Math.abs(a - mid) > .01 ? arc(c, R, Math.min(a, mid), Math.max(a, mid)) : '';
    if (d !== this.d) { this.d = d; for (const s of this.arcs) s.setAttribute('d', d); const x = c + this.tipR * Math.sin(a), y = c - this.tipR * Math.cos(a); for (const t of this.tips) { t.setAttribute('cx', x); t.setAttribute('cy', y); } }
    this.e.setAttribute('aria-valuemin', 0); this.e.setAttribute('aria-valuemax', 100); this.e.setAttribute('aria-valuenow', Math.round(n * 100)); this.e.setAttribute('aria-valuetext', text(this.p));
    this.show();
  }
  show() { const hot = this.held || this.over || this.focus; this.label.textContent = hot ? text(this.p) : this.name; this.label.classList.toggle('hot', !!hot); }
}

const pill = (x, y, w, h, cls = '', attrs = {}) => place(el('button', { class: 'caps pill ' + cls, type: 'button', ...attrs }), x, y, w, h);
/** A pill with a native menu on top, so every picker works with touch, keyboard and screen readers. */
function picker(x, y, w, h, label, options, read, write) {
  const e = place(el('div', { class: 'caps pill lit' }, `<span></span><select aria-label="${label}">${options}</select>`), x, y, w, h), s = $('select', e);
  s.addEventListener('change', () => write(s.value));
  return { e, update() { const [t, v] = read(); $('span', e).textContent = t; s.value = v; s.selectedIndex < 0 && (s.value = ''); } };
}
const bypass = pill(28, 60, 88, 26, 'lamp', { 'aria-pressed': false }); bypass.textContent = 'Bypass';
bypass.onclick = () => set('bypass', get('bypass') ? 0 : 1);
const wet = pill(324, 60, 88, 26, 'lamp', { 'aria-pressed': false, title: 'Outputs only the echo and reverb, for use on a send' }); wet.textContent = 'Wet only';
wet.onclick = () => set('wet_only', get('wet_only') ? 0 : 1);
const groups = [...new Set(PRESETS.map(p => p.group))];
const presets = picker(122, 58, 196, 30, 'Preset', groups.map(g => `<optgroup label="${g}">${PRESETS.filter(p => p.group === g).map(p => `<option>${p.name}</option>`).join('')}</optgroup>`).join(''), () => [presetName, presetName], v => { loadPreset(v); });
const step = d => { const i = PRESETS.findIndex(p => p.name === presetName); loadPreset(PRESETS[(i + d + PRESETS.length) % PRESETS.length].name); };
for (const [x, d, n] of [[122, -1, 'Previous preset'], [288, 1, 'Next preset']]) place(el('button', { class: 'arrow', type: 'button', 'aria-label': n }, `<svg viewBox="0 0 8 10" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linecap="round" stroke-linejoin="round"><path d="${d < 0 ? 'M5.5 2 2.5 5l3 3' : 'M2.5 2l3 3-3 3'}"/></svg>`), x, 58, 30, 30).onclick = () => step(d);

const orbBox = place(el('div', { class: 'orb' }, '<canvas></canvas><div class="read"><b></b><span></span></div>'), 132, 138, 176, 176);
const orb = new Orb($('canvas', orbBox)), read = $('.read', orbBox);
const hero = new Dial(220, 226, 270, true);
const meters = [['in', 34], ['out', 402]].map(([n, x]) => { place(el('div', { class: 'caps label' }, n), x - 20, 338, 44, 12); const m = place(el('div', { class: 'meter' }, '<i></i>'), x, 124, 4, 204); return { bar: $('i', m), v: 0 }; });
const knobs = [[130, 549], [310, 549], [130, 657], [310, 657]].map(([x, y]) => new Dial(x, y, 82, false));

let module = 0;
const tabs = MODULES.map((m, i) => {
  const t = place(el('button', { class: 'tab', type: 'button' }, `<span class="caps">${m.name}</span>`), 14 + i * 69, 426, 67, 36); t.onclick = () => select(i);
  const p = place(el('button', { class: 'power', type: 'button', role: 'switch', 'aria-label': `${m.name} on or off` }), 34 + i * 69, 422, 27, 20); p.onclick = () => { chipOn = null; set(m.on, get(m.on) ? 0 : 1); select(i); };
  return { t, p };
});
const opts = id => P[id].items.map((n, i) => `<option value="${i}">${n}</option>`).join('');
const choice = (id, x, w, label) => picker(x, 472, w, 26, label, opts(id), () => [id === 'tune_key' ? 'Key ' + text(P[id]) : text(P[id]), get(id)], v => { if (!id.startsWith('tune')) chipOn = null; set(id, +v); });
const keyPick = choice('tune_key', 38, 72, 'Key'), scalePick = choice('tune_scale', 116, 180, 'Scale');
const findKey = pill(302, 472, 100, 26); findKey.textContent = 'Find key'; findKey.title = 'Let it listen for a few seconds, then click to set the key and scale';
const sync = pill(246, 472, 84, 26, '', { 'aria-pressed': true });
sync.onclick = () => set('echo_sync', get('echo_sync') ? 0 : 1);
const modes = MODULES.map(m => m.mode && choice(m.mode, m.mode === 'echo_mode' ? 110 : 140, m.mode === 'echo_mode' ? 130 : 160, m.name + ' type'));
const latency = pill(160, 728, 120, 22); latency.title = 'Live: lowest delay, for recording. Studio: more look-ahead, for mixing.';
latency.onclick = () => set('latency', get('latency') ? 0 : 1);

function select(i) { module = i; refresh(); }
function refresh() {
  const m = MODULES[module], on = !!get(m.on);
  tabs.forEach(({ t, p }, i) => { const lit = !!get(MODULES[i].on); t.setAttribute('aria-pressed', i === module); t.classList.toggle('unlit', !lit); p.setAttribute('aria-checked', lit); });
  hero.attach(m.hero, m.label, on);
  knobs.forEach((k, i) => { const [id, name] = m.knobs[i]; k.attach(id === 'echo_time' && get('echo_sync') ? 'echo_div' : id, name, on); });
  for (const x of [keyPick, scalePick]) { x.e.hidden = module !== 0; x.update(); } findKey.hidden = module !== 0;
  modes.forEach((x, i) => { if (x) { x.e.hidden = i !== module; x.update(); } });
  sync.hidden = module !== 4; sync.textContent = get('echo_sync') ? 'Sync' : 'Free'; sync.setAttribute('aria-pressed', !!get('echo_sync'));
  bypass.setAttribute('aria-pressed', !!get('bypass')); wet.setAttribute('aria-pressed', !!get('wet_only'));
  presets.update();
  latency.textContent = get('latency') ? 'Studio 12.1 ms' : 'Live 3.1 ms';
  for (const b of $$('.ab')) { b.setAttribute('aria-pressed', !!get('bypass')); }
  for (const c of $$('.chip')) c.setAttribute('aria-pressed', c.dataset.id === chipOn);
  $('.mini a').textContent = get('bypass') ? 'Original' : presetName;
}
listeners.add(refresh);

// Krumhansl-Kessler key finding, as in the plugin.
findKey.onclick = () => {
  const K = [[6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88], [6.33, 2.68, 3.52, 5.38, 2.6, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17]];
  const h = tel ? [...tel.slice(11, 23)] : Array(12).fill(0), sum = h.reduce((a, b) => a + b);
  let best = -2, k0 = 0, s0 = 0;
  if (sum >= 3000) {
    K.forEach((pr, s) => { const mp = pr.reduce((a, b) => a + b) / 12; for (let k = 0; k < 12; k++) { let xy = 0, xx = 0, yy = 0; for (let i = 0; i < 12; i++) { const x = h[(i + k) % 12] - sum / 12, y = pr[i] - mp; xy += x * y; xx += x * x; yy += y * y; } const c = xy / Math.sqrt(Math.max(1e-9, xx * yy)); if (c > best) { best = c; k0 = k; s0 = s + 1; } } });
    set('tune_key', k0); set('tune_scale', s0); node.port.postMessage({ clearHistogram: true });
  }
  findKey.textContent = sum >= 3000 ? 'Found' : playing ? 'Keep singing' : 'Press play'; setTimeout(() => { findKey.textContent = 'Find key'; }, 1800);
};

// ---------------------------------------------------------------- sounds to try
const HERO = ['Radio Ready', 'Hard Tune', 'Third Harmony', 'Shimmer Choir', 'Low Phantom', 'Dub Throw', 'Telephone'];
const BLANK = preset('Blank').values;
const tuned = { tune_amount: 1, tune_speed: 12, tune_human: .1 };
const each = (id, f) => P[id].items.map((n, i) => [n, f(i)]);
const SOUNDS = [
  [['Natural', { tune_amount: .6, tune_speed: 70, tune_human: .7 }], ['Tight', tuned], ['Robotic', { tune_amount: 1, tune_speed: 0, tune_human: 0 }],
    ['Deep voice', { tune_amount: 1, tune_speed: 0, tune_human: 0, tune_pitch: -5, tune_formant: -4 }], ['Helium', { tune_amount: 1, tune_speed: 0, tune_human: 0, tune_pitch: 5, tune_formant: 5 }]],
  [...each('lay_mode', i => ({ ...tuned, lay_on: 1, lay_mode: i, lay_level: .65 })), ['Double', { lay_on: 1, lay_double: .75, lay_detune: 18 }]],
  each('dyn_mode', i => ({ dyn_comp: .75, dyn_mode: i, dyn_deess: .35, dyn_lowcut: 80 })),
  each('warm_mode', i => ({ warm_drive: .7, warm_mode: i })),
  each('echo_mode', i => ({ echo_on: 1, echo_mode: i, echo_mix: .34, echo_fb: i === 3 ? .6 : .42, echo_div: i === 3 ? 3 : 5 })),
  each('rev_mode', i => ({ rev_mode: i, rev_mix: .4, rev_decay: [1.8, 3.4, .8, 1.5, 6, 9][i] })),
];
function chip(box, id, name, run) { const c = el('button', { class: 'chip', type: 'button', 'aria-pressed': false, 'data-id': id }, `<i aria-hidden="true"><b></b><b></b><b></b></i>${name}`); c.onclick = () => { if (chipOn === id && playing) return pause(); run(); play(); }; box.append(c); }
for (const n of HERO) chip($('[data-presets]'), n, n, () => loadPreset(n));
/** Switch every other module off, so each chip is that one effect on its own. Harmonies keep the tuner. */
const solo = m => Object.fromEntries(MODULES.map((q, i) => [q.on, i === m || (m === 1 && i === 0) ? 1 : 0]));
const sections = $$('[data-module]');
sections.forEach((s, m) => SOUNDS[m].forEach(([n, v]) => chip($('.chips', s), `${m}/${n}`, n, () => { apply({ ...BLANK, ...solo(m), ...v }, n, `${m}/${n}`); select(m); })));
// The open module follows the section you are reading.
const follow = new IntersectionObserver(es => { for (const e of es) if (e.isIntersecting && matchMedia('(min-width: 921px)').matches) select(+e.target.dataset.module); }, { rootMargin: '-45% 0px -50%' });
sections.forEach(s => follow.observe(s));

// ---------------------------------------------------------------- audio
const CLIPS = { soprano: { url: 'audio/soprano.mp3', key: 0, scale: 1 }, tenor: { url: 'audio/tenor.mp3', key: 5, scale: 1 } };
const buffers = {}, note = $('.note'), seek = $('.wave input'), waveBox = $('.wave canvas');
let ctx, node, out, src, stream, micNode, tel, source = 'soprano', playing = false, wanted = 0, offset = 0, startedAt = 0, idle;
const rawClips = Object.fromEntries(Object.keys(CLIPS).map(k => [k, null]));
const fetchClip = k => rawClips[k] ??= fetch(CLIPS[k].url).then(r => { if (!r.ok) throw new Error(r.status); return r.arrayBuffer(); }).catch(e => { rawClips[k] = null; throw e; });
let booting;
function boot() {
  return booting ??= (async () => {
    const AC = window.AudioContext || window.webkitAudioContext;
    if (!AC || !window.AudioWorkletNode) throw new Error('unsupported');
    ctx = new AC({ latencyHint: 'interactive' });
    ctx.resume();
    const [wasm] = await Promise.all([fetch('syrene.wasm').then(r => { if (!r.ok) throw new Error(r.status); return r.arrayBuffer(); }), ctx.audioWorklet.addModule('worklet.js')]);
    node = new AudioWorkletNode(ctx, 'syrene', { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2], processorOptions: { wasm, params: values } });
    node.port.onmessage = e => { tel = e.data; heard(tel); };
    node.onprocessorerror = () => { say('The audio engine stopped. Reload the page to start it again.'); pause(); };
    out = new GainNode(ctx, { gain: 1 }); node.connect(out).connect(ctx.destination);
  })().catch(e => { booting = null; ctx?.close(); throw e; });
}
let noteTimer;
/** Shows a message over the panel. Information fades after a while; problems stay until the next action. */
const say = (t, info) => { note.textContent = t; clearTimeout(noteTimer); if (info) noteTimer = setTimeout(() => { note.textContent = ''; }, 9000); };
async function buffer(k) { return buffers[k] ??= await ctx.decodeAudioData((await fetchClip(k)).slice(0)); }
const position = () => { const b = buffers[source]; return b ? (playing ? (offset + ctx.currentTime - startedAt) % b.duration : offset) : 0; };

async function play() {
  const turn = ++wanted;
  $('.deck .play').classList.add('used');
  try {
    const ready = boot(); // keep the AudioContext inside the click
    ctx?.resume();
    await ready;
    if (source === 'mic') await openMic();
    else if (source !== 'file') await buffer(source);
    if (turn !== wanted) return;
    stopSource();
    clearTimeout(idle);
    if (source === 'mic') micNode.connect(node);
    else { src = new AudioBufferSourceNode(ctx, { buffer: buffers[source], loop: true }); src.connect(node); offset %= buffers[source].duration; src.start(0, offset); startedAt = ctx.currentTime; }
    setPlaying(true);
    if (CLIPS[source]) say('');
  } catch (e) {
    if (turn !== wanted) return;
    setPlaying(false);
    say(e.name === 'NotAllowedError' ? 'The browser blocked the microphone. Allow it in the address bar, then try again.' : e.name === 'NotFoundError' ? 'No microphone found. Plug one in, then try again.'
      : e.message === 'unsupported' ? "This browser can't run the demo. Try a current version of Chrome, Edge, Firefox or Safari." : "The demo couldn't load. Check your connection, then press play again.");
    if (source === 'mic') pick('soprano', true);
  }
}
function stopSource() {
  if (src) { if (playing) offset = position(); src.stop(); src.disconnect(); src = null; }
  micNode?.disconnect();
}
function pause() {
  wanted++;
  stopSource(); closeMic(); setPlaying(false);
  // Let echoes and reverb ring out before the audio thread rests.
  clearTimeout(idle); idle = setTimeout(() => ctx?.suspend(), 9000);
}
function setPlaying(p) { playing = p; document.body.classList.toggle('playing', p); for (const b of $$('.play')) b.setAttribute('aria-label', p ? 'Pause' : 'Play'); updateMini(); }
async function openMic() {
  if (stream) return;
  if (!navigator.mediaDevices?.getUserMedia) throw new Error('unsupported');
  say('Waiting for microphone access.');
  stream = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
  micNode = ctx.createMediaStreamSource(stream);
  say('Live from your mic. Wear headphones, or it will feed back. Nothing is recorded or uploaded.', true);
}
function closeMic() { stream?.getTracks().forEach(t => t.stop()); stream = null; micNode?.disconnect(); micNode = null; }
function pick(k, quiet) {
  if (k !== source) { stopSource(); closeMic(); offset = 0; hist.length = 0; }
  source = k;
  if (CLIPS[k]) { set('tune_key', CLIPS[k].key, true); set('tune_scale', CLIPS[k].scale); if (!quiet) say(''); }
  else { set('tune_scale', 0); node?.port.postMessage({ clearHistogram: true }); }
  for (const b of $$('[data-src]')) b.setAttribute('aria-pressed', b.dataset.src === k);
  seek.disabled = k === 'mic';
  peaks = null; loadPeaks();
}
for (const b of $$('.play')) b.onclick = () => playing ? pause() : play();
for (const b of $$('.ab')) b.onclick = () => { set('bypass', get('bypass') ? 0 : 1); };
const filePick = $('.deck input[type=file]');
for (const b of $$('[data-src]')) b.onclick = () => {
  if (b.dataset.src === 'file') return filePick.click();
  pick(b.dataset.src); play();
};
async function useFile(f) {
  if (!f) return;
  try {
    const ready = boot(); ctx?.resume(); await ready;
    buffers.file = await ctx.decodeAudioData(await f.arrayBuffer());
  } catch { return say("That file couldn't be read as audio. Try a WAV, MP3 or M4A."); }
  stopSource(); source = ''; pick('file'); say(`${f.name} stays on your device. After a few seconds, press Find Key to tune it to its own key.`, true); play();
}
filePick.onchange = () => { useFile(filePick.files[0]); filePick.value = ''; };
const rig = $('.rigbox');
rig.addEventListener('dragover', e => e.preventDefault());
rig.addEventListener('drop', e => { e.preventDefault(); useFile(e.dataTransfer.files[0]); });
seek.oninput = () => { const b = buffers[source]; if (!b) return; const was = playing; stopSource(); offset = seek.value / 1000 * b.duration; if (was) { src = new AudioBufferSourceNode(ctx, { buffer: b, loop: true }); src.connect(node); src.start(0, offset); startedAt = ctx.currentTime; } };
addEventListener('keydown', e => { if (e.code === 'Space' && e.target === document.body) { e.preventDefault(); playing ? pause() : play(); } });

// Waveform
let peaks = null;
async function loadPeaks() {
  const k = source; let b = buffers[k];
  if (!b && CLIPS[k]) { try { b = await new OfflineAudioContext(1, 1, 44100).decodeAudioData((await fetchClip(k)).slice(0)); } catch { return; } }
  if (!b || k !== source) return;
  const d = b.getChannelData(0), N = 120, n = Math.floor(d.length / N), step = Math.max(1, n >> 9);
  const p = Array.from({ length: N }, (_, i) => { let m = 0; for (let j = i * n; j < (i + 1) * n; j += step) m = Math.max(m, Math.abs(d[j])); return m; }), top = Math.max(...p, .01);
  peaks = p.map(x => x / top);
}
function fit(c) { const r = Math.min(2, devicePixelRatio || 1), w = Math.round(c.clientWidth * r), h = Math.round(c.clientHeight * r); if (c.width !== w || c.height !== h) { c.width = w; c.height = h; } const g = c.getContext('2d'); g.setTransform(r, 0, 0, r, 0, 0); g.clearRect(0, 0, w, h); return [g, w / r, h / r]; }
const micBars = [];
function drawWave() {
  const [g, w, h] = fit(waveBox), n = Math.floor(w / 4), live = source === 'mic', at = live ? 1 : position() / (buffers[source]?.duration || 1);
  for (let i = 0; i < n; i++) {
    const x = i / n, v = live ? micBars[micBars.length - n + i] || 0 : peaks ? peaks[Math.floor(x * peaks.length)] : 0, bh = Math.max(2, v * (h - 6));
    g.fillStyle = x < at && (playing || offset) ? (get('bypass') ? '#f0f6fc' : '#a8dcff') : '#4b5560';
    g.beginPath(); g.roundRect ? g.roundRect(i * 4, (h - bh) / 2, 2.4, bh, 1.2) : g.rect(i * 4, (h - bh) / 2, 2.4, bh); g.fill();
  }
  if (document.activeElement !== seek) seek.value = at * 1000;
}

// ---------------------------------------------------------------- pitch graph
const hist = [], graph = $('.pitch canvas'), sayPitch = $('.say'), SPAN = 6;
let clock = 0;
TRACE.forEach((p, i) => hist.push({ t: i * 1024 / 48000, p: p ? p[0] : 0, s: p ? p[1] : 0 }));
clock = SPAN; hist.baked = true;
let centre = 65.5;
function heard(t) {
  if (!playing) return;
  if (hist.baked) { hist.length = 0; hist.baked = false; clock = 0; }
  clock += 1024 / ctx.sampleRate;
  hist.push({ t: clock, p: t[4], s: get('bypass') ? 0 : t[6] });
  while (hist.length && hist[0].t < clock - SPAN - .5) hist.shift();
  micBars.push(Math.min(1, t[8] * 1.2)); if (micBars.length > 200) micBars.shift();
}
function drawPitch() {
  const r = graph.getBoundingClientRect(); if (r.bottom < 0 || r.top > innerHeight) return;
  const [g, w, h] = fit(graph), left = 44, seen = hist.filter(q => q.p > 0 && q.t > clock - SPAN), rows = 15;
  if (seen.length > 8) { const ps = seen.map(q => q.p + q.s / 2).sort((a, b) => a - b), c = (ps[Math.floor(ps.length * .04)] + ps[Math.floor(ps.length * .96)]) / 2; centre += (c - centre) * (hist.baked ? 1 : .04); }
  const y = p => h / 2 - (p - centre) * h / rows, x = t => left + (w - left) * (1 - (clock - t) / SPAN), key = get('tune_key'), mask = [4095, 2741, 1453, 2477, 1709, 1717, 661, 1193, 1257][get('tune_scale')];
  g.font = '500 12px "Mona Sans", sans-serif'; g.textBaseline = 'middle'; g.textAlign = 'right';
  for (let n = Math.floor(centre - rows / 2); n <= centre + rows / 2 + 1; n++) {
    if (!(mask >> ((n - key + 120) % 12) & 1)) continue;
    g.fillStyle = '#1b222b'; g.fillRect(left, Math.round(y(n)), w - left, 1);
    g.fillStyle = '#7d8794'; if (mask !== 4095 || n % 2 === 0) g.fillText(NOTES[(n + 120) % 12] + (Math.floor(n / 12) - 1), left - 10, y(n));
  }
  g.save(); g.beginPath(); g.rect(left, 0, w - left, h); g.clip(); g.lineJoin = g.lineCap = 'round';
  const line = (f, colour, width) => { g.strokeStyle = colour; g.lineWidth = width; g.beginPath(); let last = null; for (const q of hist) { if (!q.p) { last = null; continue; } const v = f(q); if (last === null || Math.abs(v - last) > 1.6) g.moveTo(x(q.t), y(v)); else g.lineTo(x(q.t), y(v)); last = v; } g.stroke(); };
  line(q => q.p, '#c78a5b', 2);
  if (!get('bypass')) line(q => q.p + q.s, '#a8dcff', 2.5);
  g.restore();
}

// ---------------------------------------------------------------- frame
const lift = (e, ref) => Math.min(1, (Math.max(0, e) / ref) ** .6), calm = matchMedia('(prefers-reduced-motion: reduce)');
const mini = $('.mini'), deck = $('.deck');
let deckSeen = true, lastFrame = 0, frames = 0, sayAt = 0;
new IntersectionObserver(([e]) => { deckSeen = e.isIntersecting; updateMini(); }).observe(deck);
function updateMini() { mini.hidden = deckSeen || !node || (!playing && mini.hidden); }
function frame(now) {
  requestAnimationFrame(frame);
  const ringing = ctx?.state === 'running', dt = Math.min(.1, (now - lastFrame) / 1000);
  if (!ringing && now - lastFrame < 40) return;
  lastFrame = now; frames++;
  if (stale && node) { node.port.postMessage({ params: values }); stale = false; }
  const s = { level: 0, low: 0, mid: 0, high: 0, bend: 0, warmth: 0, layers: 0, echo: 0, reverb: 0, squash: 0 }, t = ringing ? tel : null;
  if (!get('bypass')) {
    if (t) { s.level = lift(t[0], .35); s.low = lift(t[1], .25); s.mid = lift(t[2], .25); s.high = lift(t[3], .08); s.bend = clamp(t[6] * .5, -1, 1) * (t[5] >= 0 ? 1 : 0); s.squash = Math.min(1, t[7] / 15); }
    s.warmth = get('warm_drive') * get('warm_on'); s.layers = Math.max(get('lay_level'), .5 * get('lay_double')) * get('lay_on');
    s.echo = Math.min(1, 2 * get('echo_mix')) * get('echo_on'); s.reverb = get('rev_mix') * get('rev_on');
  }
  const box = orbBox.getBoundingClientRect(), visible = box.bottom > 0 && box.top < innerHeight;
  if (visible && (ringing || !calm.matches || frames < 3 || frames % 12 === 0)) { orb.advance(!ringing && calm.matches ? 1e-4 : dt, s); orb.render(); }
  // Readout inside the orb
  let big = '', small = '';
  if (t && !get('bypass')) {
    if (module === 0 && t[5] >= 0) { const n = Math.round(t[4] + t[6]), c = Math.round(t[6] * 100); big = NOTES[(n + 120) % 12] + (Math.floor(n / 12) - 1); small = (c > 0 ? '+' : '') + c + ' ct'; }
    else if (module === 2 && t[7] > .3) { big = '-' + t[7].toFixed(1); small = 'dB'; }
  }
  read.classList.toggle('on', !!big);
  if (big && now > sayAt) { sayAt = now + 60; read.firstChild.textContent = big; read.lastChild.textContent = small; }
  meters.forEach((m, i) => { const db = t ? 20 * Math.log10(Math.max(1e-5, t[8 + i])) : -60, v = clamp((db + 60) / 60, 0, 1); m.v = v > m.v ? v : Math.max(v, m.v - dt * .55); m.bar.style.transform = `translateY(${(100 * (1 - m.v)).toFixed(1)}%)`; });
  if (playing) { const l = t ? [t[1] / .16, t[2] / .16, t[3] / .05] : [0, 0, 0]; $$('.chip[aria-pressed=true] b').forEach((b, i) => b.style.setProperty('--l', clamp(l[i % 3], 0, 1).toFixed(2))); }
  drawWave(); drawPitch();
  if (frames % 6 === 0) sayPitch.textContent = hist.baked ? 'A soprano, with retune at its fastest' : t && t[4] > 0 && !get('bypass') ? `Moved ${(t[6] > 0 ? '+' : '') + Math.round(t[6] * 100)} cents` : '';
}

// ---------------------------------------------------------------- page
const os = (() => { const s = (navigator.userAgentData?.platform || navigator.platform || '') + navigator.userAgent; return /iPhone|iPad|Android/i.test(s) || (/Mac/.test(s) && navigator.maxTouchPoints > 1) ? null : /Win/i.test(s) ? 'win' : /Mac/i.test(s) ? 'mac' : /Linux|X11/i.test(s) ? 'linux' : null; })();
const osTabs = $$('[role=tab]');
function openTab(t, focus) { for (const b of osTabs) { const on = b === t; b.setAttribute('aria-selected', on); b.tabIndex = on ? 0 : -1; $('#' + b.getAttribute('aria-controls')).hidden = !on; } if (focus) t.focus(); }
osTabs.forEach((t, i) => { t.onclick = () => openTab(t); t.onkeydown = e => { const d = { ArrowRight: 1, ArrowLeft: -1 }[e.key]; if (d) openTab(osTabs[(i + d + 3) % 3], true); }; });
if (os) { openTab($('#t-' + os)); const b = $('[data-primary]'), real = $(`#p-${os} .btn`); b.href = real.href; b.textContent = real.firstChild.textContent.trim(); b.addEventListener('click', () => { location.hash = 'install'; }); }
for (const b of $$('[data-copy]')) b.onclick = async () => { try { await navigator.clipboard.writeText(b.previousElementSibling.textContent); b.textContent = 'Copied'; } catch { b.textContent = 'Press Ctrl+C'; getSelection().selectAllChildren(b.previousElementSibling); } setTimeout(() => { b.textContent = 'Copy'; }, 1800); };

pick('soprano'); loadPreset('Hard Tune');
requestAnimationFrame(frame);
