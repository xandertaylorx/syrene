// Runs Syrene's audio engine on the browser's audio thread.
class Syrene extends AudioWorkletProcessor {
  constructor({ processorOptions: { wasm, params } }) {
    super();
    const nop = () => 0;
    const { exports: e } = new WebAssembly.Instance(new WebAssembly.Module(wasm), { wasi_snapshot_preview1: { fd_close: nop, fd_seek: nop, fd_write: nop } });
    e._initialize();
    e.init(sampleRate);
    this.e = e;
    this.n = params.length;
    this.map();
    this.q.set(params);
    this.count = 0;
    this.port.onmessage = ({ data }) => {
      this.map();
      if (data.params) this.q.set(data.params);
      else if (data.clearHistogram) e.clear_histogram();
    };
  }
  // Views go stale if the engine's memory ever grows.
  map() {
    if (this.mem === this.e.memory.buffer) return;
    const b = this.mem = this.e.memory.buffer, f = (p, n) => new Float32Array(b, p, n);
    this.q = f(this.e.params(), this.n);
    this.in = [f(this.e.input(0), 128), f(this.e.input(1), 128)];
    this.out = [f(this.e.output(0), 128), f(this.e.output(1), 128)];
    this.tel = f(this.e.telemetry(), 23);
  }
  process([input], [output]) {
    this.map();
    const n = output[0].length;
    for (let c = 0; c < 2; c++) {
      const x = input[c] || input[0];
      if (x) this.in[c].set(x); else this.in[c].fill(0);
    }
    this.e.process(n);
    for (let c = 0; c < output.length; c++) output[c].set(this.out[c].subarray(0, n));
    if (++this.count % 8 === 0) { this.port.postMessage(this.tel.slice()); this.e.clear_peaks(); }
    return true;
  }
}
registerProcessor('syrene', Syrene);
