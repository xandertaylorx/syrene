// Renders a vocal through the plugin and through the browser engine, for every preset, and compares the two.
//   node web/check.mjs path/to/SyreneTests vocal.wav      (vocal: 16-bit mono WAV)
import { readFileSync, mkdtempSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
const root = new URL('..', import.meta.url);
const { PARAMS, PRESETS } = await import(new URL('site/params.js', root));
const module = await WebAssembly.compile(readFileSync(new URL('site/syrene.wasm', root)));
const [tests, wav] = process.argv.slice(2);
const dir = mkdtempSync(join(tmpdir(), 'syrene-'));

function readWav(path) {
  const b = readFileSync(path); let p = 12, fmt, data;
  while (p < b.length - 8) { const id = b.toString('latin1', p, p + 4), n = b.readUInt32LE(p + 4); if (id === 'fmt ') fmt = p + 8; if (id === 'data') data = [p + 8, Math.min(n, b.length - p - 8)]; p += 8 + n + (n & 1); }
  const ch = b.readUInt16LE(fmt + 2), sr = b.readUInt32LE(fmt + 4), by = b.readUInt16LE(fmt + 14) / 8, n = data[1] / by / ch;
  return { sr, ch: Array.from({ length: ch }, (_, c) => Float32Array.from({ length: n }, (_, i) => b.readIntLE(data[0] + (i * ch + c) * by, by) / 2 ** (by * 8 - 1))) };
}
const src = readWav(wav);
let bad = 0, ms = 0, secs = 0;
for (const preset of PRESETS) {
  const out = join(dir, 'o.wav');
  execFileSync(tests, ['--render', wav, out, preset.name]);
  const ref = readWav(out).ch;
  const { exports: e } = await WebAssembly.instantiate(module, { wasi_snapshot_preview1: { fd_close: () => 0, fd_seek: () => 0, fd_write: () => 0 } });
  e._initialize(); e.init(src.sr);
  const F = (p, n) => new Float32Array(e.memory.buffer, p, n);
  const q = F(e.params(), PARAMS.length); PARAMS.forEach((p, i) => { if (p.id in preset.values) q[i] = preset.values[p.id]; });
  let err = 0, sig = 0; const t0 = performance.now(), N = ref[0].length;
  for (let i = 0; i + 128 <= N; i += 128) {
    for (let c = 0; c < 2; c++) { const b = F(e.input(c), 128); b.fill(0); b.set(src.ch[0].subarray(i, i + 128)); }
    e.process(128);
    for (let c = 0; c < 2; c++) { const o = F(e.output(c), 128); for (let k = 0; k < 128; k++) { const r = ref[c][i + k]; err += (o[k] - r) ** 2; sig += r * r; } }
  }
  ms += performance.now() - t0; secs += N / src.sr;
  const db = 10 * Math.log10(err / sig + 1e-20), ok = db < -40; if (!ok) bad++;
  console.log(`${ok ? 'ok  ' : 'DIFF'} ${preset.name.padEnd(18)} difference ${db.toFixed(1)} dB`);
}
console.log(`engine speed: ${(ms / secs / 10).toFixed(1)}% of one core`);
process.exit(bad ? 1 : 0);
