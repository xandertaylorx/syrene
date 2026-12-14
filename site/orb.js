// The plugin's orb (Source/ui/Orb.h), ported to a fragment shader.
const BLUE = [[0, 'e9f8ff'], [.022, '9fd0ee'], [.055, '0a1c44'], [.16, '123c7c'], [.32, '2f78b8'], [.52, '9cc6dd'], [.74, 'e6eff2'], [.9, 'c3d8e2'], [.975, '86b2cc'], [1, 'e9f8ff']];
const WARM = [[0, 'fff3df'], [.022, 'f2c48d'], [.055, '2b0f1c'], [.16, '6a2430'], [.32, 'bd5a3c'], [.52, 'e8ab74'], [.74, 'f8ead6'], [.9, 'ebcfae'], [.975, 'd49a6a'], [1, 'fff3df']];
const rgb = h => [0, 2, 4].map(i => parseInt(h.substr(i, 2), 16) / 255);
function ramp(stops) {
  return Array.from({ length: 256 }, (_, i) => {
    const x = i / 256; let k = 0;
    while (k < stops.length - 2 && x > stops[k + 1][0]) k++;
    let f = (x - stops[k][0]) / (stops[k + 1][0] - stops[k][0]); f = f * f * (3 - 2 * f);
    const a = rgb(stops[k][1]), b = rgb(stops[k + 1][1]);
    return a.map((v, c) => v + (b[c] - v) * f);
  });
}
const blur = r => r.map((_, i) => [0, 1, 2].map(c => { let a = 0, w = 0; for (let d = -40; d <= 40; d++) { const k = 41 - Math.abs(d); a += r[(i + d + 256) % 256][c] * k; w += k; } return a / w; }));

const FRAG = `precision highp float;
uniform sampler2D lut; uniform float size,t,ring,ca,sa,swell,rip,freq,rings,spark,squeeze,seed;
float hash(vec2 p){p=fract(p*vec2(.1031,.1030)+seed);p+=dot(p,p.yx+33.33);return fract((p.x+p.y)*p.x);}
void main(){
  vec2 f=gl_FragCoord.xy/size*2.-1.; f.y=-f.y;
  float r2=dot(f,f), lens=(.86+.24*r2)*squeeze; vec2 p=f*lens;
  float u=p.x*ca+p.y*sa, v=p.y*ca-p.x*sa;
  float w1=sin(1.9*v+.31*t+.9*sin(1.4*u-.23*t));
  float w2=sin(2.5*u+1.2*v-.19*t+1.1*w1);
  float w3=sin(4.6*v-2.1*u+1.35*t+1.6*w2);
  float w4=sin(9.*r2-ring);
  float ph=(u*1.25+swell*w1+.26*w2+rip*w3+rings*w4)*freq+.045*t;
  float e=clamp((1.-r2)*2.3,0.,1.);
  vec2 h=f+vec2(.28,.46);
  float sh=.22+.78*e*(2.-e)+.16*max(0.,1.-4.5*(h.x*h.x+2.2*h.y*h.y));
  vec3 c=texture2D(lut,vec2(ph,.5)).rgb;
  float n=hash(floor(gl_FragCoord.xy*264./size))-.5;
  gl_FragColor=vec4(c*sh*(1.+n*(.045+.15*spark*c.g*c.g)),1.);
}`;

export class Orb {
  constructor(canvas) {
    this.c = canvas;
    this.cool = ramp(BLUE); this.amber = ramp(WARM); this.coolSoft = blur(this.cool); this.amberSoft = blur(this.amber);
    this.s = { level: 0, low: 0, mid: 0, high: 0, bend: 0, warmth: 0, layers: 0, echo: 0, reverb: 0, squash: 0 };
    this.t = 21; this.ring = 0; this.px = new Uint8Array(1024);
    canvas.addEventListener('webglcontextlost', e => { e.preventDefault(); this.gl = null; });
    canvas.addEventListener('webglcontextrestored', () => this.setup());
    this.setup();
  }
  setup() {
    const gl = this.c.getContext('webgl', { antialias: false, alpha: false, preserveDrawingBuffer: true });
    if (!gl) return;
    const pr = gl.createProgram();
    for (const [type, src] of [[gl.VERTEX_SHADER, 'attribute vec2 a;void main(){gl_Position=vec4(a,0.,1.);}'], [gl.FRAGMENT_SHADER, FRAG]]) {
      const sh = gl.createShader(type); gl.shaderSource(sh, src); gl.compileShader(sh);
      if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) { console.warn(gl.getShaderInfoLog(sh)); return; }
      gl.attachShader(pr, sh);
    }
    gl.linkProgram(pr); gl.useProgram(pr);
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
    const a = gl.getAttribLocation(pr, 'a'); gl.enableVertexAttribArray(a); gl.vertexAttribPointer(a, 2, gl.FLOAT, false, 0, 0);
    gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
    for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.REPEAT], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v);
    this.u = new Proxy({}, { get: (o, k) => o[k] ??= gl.getUniformLocation(pr, k) });
    this.gl = gl;
  }
  advance(dt, to) {
    const s = this.s, ease = (k, up, down) => { s[k] += (1 - Math.exp(-dt / (to[k] > s[k] ? up : down))) * (to[k] - s[k]); };
    ease('level', .04, .3); ease('low', .06, .35); ease('mid', .05, .25); ease('high', .03, .18); ease('bend', .06, .06);
    ease('warmth', .2, .2); ease('layers', .3, .3); ease('echo', .2, .2); ease('reverb', .2, .2); ease('squash', .05, .2);
    this.t += dt * (.35 + 2.6 * s.level); this.ring += dt * 5;
  }
  render() {
    const { gl, u, s, t } = this; if (!gl) return;
    const size = Math.round(this.c.clientWidth * Math.min(2, devicePixelRatio || 1)) || 352;
    if (this.c.width !== size) { this.c.width = this.c.height = size; gl.viewport(0, 0, size, size); }
    const soft = Math.min(.75, s.reverb * .9), lum = .58 + .46 * Math.min(1, s.level * 1.5), w = s.warmth * .8;
    for (let i = 0; i < 256; i++) {
      for (let c = 0; c < 3; c++) {
        const a = this.cool[i][c] + (this.amber[i][c] - this.cool[i][c]) * w, b = this.coolSoft[i][c] + (this.amberSoft[i][c] - this.coolSoft[i][c]) * w;
        this.px[i * 4 + c] = Math.min(255, (a + (b - a) * soft) * lum * 255);
      }
      this.px[i * 4 + 3] = 255;
    }
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 256, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, this.px);
    const ang = .62 + .14 * Math.sin(t * .11) + .22 * s.bend, f = (k, v) => gl.uniform1f(u[k], v);
    f('size', size); f('t', t); f('ring', this.ring); f('ca', Math.cos(ang)); f('sa', Math.sin(ang));
    f('swell', .46 + .34 * s.low); f('rip', .13 * s.mid); f('freq', 1.05 + .42 * s.layers + .1 * s.level);
    f('rings', s.echo * (.05 + .26 * s.level)); f('spark', .1 + .9 * s.high); f('squeeze', 1 + .16 * s.squash); f('seed', Math.random());
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
}
