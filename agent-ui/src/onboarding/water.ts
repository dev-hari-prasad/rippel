// A real water surface for the onboarding backdrop.
//
// The surface is a height field simulated on the GPU with the damped wave
// equation (two ping-pong RGBA16F textures: r = height, g = velocity). A drop
// pushes a smooth crater into the field; the simulation turns it into the
// crater-rebound-rings sequence you see when a drop hits water, the rings
// reflect off the edges and interfere, and everything slowly settles.
//
// Rendering is refraction only: the backdrop "paper" (colour fields plus a
// fine grain) is sampled through the slope of the water, so the ripple shows
// up as the surface itself bending - no highlights or overlays on top.

export type Rgb = [number, number, number];
export interface Palette {
  base: Rgb;
  a: Rgb;
  b: Rgb;
  c: Rgb;
}

const VERT = `#version 300 es
in vec2 p;
out vec2 uv;
void main() {
  uv = p * 0.5 + 0.5;
  gl_Position = vec4(p, 0.0, 1.0);
}`;

const UPDATE = `#version 300 es
precision highp float;
uniform sampler2D s;
uniform vec2 texel;
in vec2 uv;
out vec4 o;
void main() {
  vec4 i = texture(s, uv);
  float avg = (
    texture(s, uv + vec2(texel.x, 0.0)).r +
    texture(s, uv - vec2(texel.x, 0.0)).r +
    texture(s, uv + vec2(0.0, texel.y)).r +
    texture(s, uv - vec2(0.0, texel.y)).r) * 0.25;
  i.g += (avg - i.r) * 2.0;
  i.g *= 0.985;    // energy loss per step: rings stay local and fade fast
  i.r += i.g;
  i.r *= 0.9995;   // the surface relaxes back to flat
  o = i;
}`;

const DROP = `#version 300 es
precision highp float;
const float PI = 3.141592653589793;
uniform sampler2D s;
uniform vec2 center;
uniform float radius;
uniform float strength;
uniform float aspect;
in vec2 uv;
out vec4 o;
void main() {
  vec4 i = texture(s, uv);
  vec2 d = uv - center;
  d.x *= aspect;
  float w = max(0.0, 1.0 - length(d) / radius);
  w = 0.5 - cos(w * PI) * 0.5;
  i.r += w * strength;
  o = i;
}`;

const RENDER = `#version 300 es
precision highp float;
uniform sampler2D s;
uniform vec2 texel;
uniform vec2 res;
uniform float aspect;
uniform float t;
uniform vec3 base, ca, cb, cc;
uniform float panelX;   // 0 = no panel; else the panel's right edge (0..1)
uniform vec3 panel;
uniform float panelGlass; // 1 = frosted glass panel, 0 = solid
uniform float panelWave;  // 1 = the edge moves with the waves, 0 = still
uniform float panelShape; // 0 straight, 1 concave, 2 convex, 3 wave, 4 fade, 5 seam, 6 mist, 7 faded convex, 8 faded concave, 9 faded seam
in vec2 uv;
out vec4 o;

float blob(vec2 p, vec2 c, float r) {
  vec2 d = p - c;
  return exp(-dot(d, d) / (r * r));
}

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash(i), hash(i + vec2(1, 0)), u.x),
             mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), u.x), u.y);
}

// The "paper": slow colour fields with a fine fibre grain baked in. The grain
// is part of the surface, so when the water bends the surface the grain bends
// with it - that is what makes the ripple read as being on the paper.
// The colour fields alone: smooth, no grain (also what frosted glass sees).
vec3 field(vec2 q) {
  vec2 p = vec2(q.x * aspect, q.y);
  float A = aspect;
  vec2 a = vec2(A * (0.22 + 0.10 * sin(t * 0.070)), 0.78 + 0.08 * cos(t * 0.090));
  vec2 b = vec2(A * (0.82 + 0.08 * cos(t * 0.060)), 0.55 + 0.12 * sin(t * 0.080));
  vec2 c = vec2(A * (0.48 + 0.12 * sin(t * 0.050 + 1.7)), 0.10 + 0.08 * cos(t * 0.070));
  vec3 col = base;
  col = mix(col, ca, blob(p, a, 0.55) * 0.95);
  col = mix(col, cb, blob(p, b, 0.50) * 0.85);
  col = mix(col, cc, blob(p, c, 0.60) * 0.90);
  return col;
}

vec3 paper(vec2 q) {
  vec2 px = q * res;
  float grain = noise(px * 0.9) * 0.6 + noise(px * 0.23) * 0.4;
  return field(q) * (0.94 + grain * 0.12);
}

float h(vec2 p) { return texture(s, p).r; }

void main() {
  float hl = h(uv - vec2(texel.x, 0.0));
  float hr = h(uv + vec2(texel.x, 0.0));
  float hd = h(uv - vec2(0.0, texel.y));
  float hu = h(uv + vec2(0.0, texel.y));
  vec2 slope = vec2(hl - hr, hd - hu);

  // Refraction only: the surface is displaced under the water. No glints,
  // no added light - just the paper bending.
  vec3 col = paper(uv + slope * 0.11);

  // A whisper of shading from the slope so the rings have depth.
  col *= 1.0 + clamp(dot(slope, vec2(-0.6, 0.8)) * 1.6, -0.07, 0.07);

  // The left panel, drawn as part of the water: its edge is pushed around by
  // the wave heights (and a slow ambient sway), so ripples move the edge.
  if (panelX > 0.0) {
    float here = h(uv);
    float sway = sin(uv.y * 9.0 + t * 0.9) * 0.0016 + sin(uv.y * 23.0 - t * 1.3) * 0.0007;
    // The edge's resting shape, then the waves on top (when they're on).
    float yy = uv.y * 2.0 - 1.0;
    float arc = (1.0 - yy * yy) * 0.022;
    int k = int(panelShape + 0.5);
    float shape = k == 1 || k == 8 ? -arc
      : k == 2 || k == 7 ? arc
      : k == 3 ? sin(uv.y * 3.14159 * 3.0 + t * 0.35) * 0.005
      : 0.0;
    float edge = panelX + shape + (here * 0.09 + sway) * panelWave;
    // Soft edges for fade, mist and the faded variants; crisp otherwise.
    float soft = k == 7 ? 0.15 : k == 4 || k == 8 ? 0.07 : k == 6 ? 0.11 : k == 9 ? 0.05 : 0.0;
    float aa = 1.0 / res.x + soft;
    float m = 1.0 - smoothstep(edge - aa - soft * 0.6, edge + aa * 0.3, uv.x);
    // The line where glass meets water: a hairline, a glowing seam, or none
    // on the soft edges.
    float lineW = 1.4 / res.x;
    float rimAmt = soft > 0.0 ? 0.0 : mix(0.08, 0.13, panelGlass);
    float rim = exp(-pow((uv.x - edge) / lineW, 2.0)) * rimAmt;
    if (k == 5) {
      float mid = 1.0 - abs(yy);
      rim = exp(-pow((uv.x - edge) / lineW, 2.0)) * (0.06 + 0.22 * mid)
          + exp(-pow((uv.x - edge) / (40.0 / res.x), 2.0)) * 0.05 * mid;
    }
    if (k == 9) {
      // Faded seam: no hairline, just the soft glow fading toward the ends.
      float mid = 1.0 - abs(yy);
      rim = exp(-pow((uv.x - edge) / (40.0 / res.x), 2.0)) * 0.07 * mid;
    }
    // Frosted glass: the water's colours, blurred (no ripples, no grain),
    // tinted with the panel colour and a faint frost of its own.
    vec2 px = uv * res;
    float frost = noise(px * 0.55) * 0.5 + noise(px * 1.7) * 0.5;
    vec3 glass = mix(field(uv) * 1.08, panel, 0.6) * (0.97 + frost * 0.06);
    vec3 surface = mix(panel, glass, panelGlass);
    col = mix(col + rim, surface, m);
  }

  o = vec4(col, 1.0);
}`;

interface Program {
  prog: WebGLProgram;
  u: Record<string, WebGLUniformLocation | null>;
}

interface Target {
  tex: WebGLTexture;
  fbo: WebGLFramebuffer;
}

const lerp = (a: number, b: number, k: number) => a + (b - a) * k;
const lerpRgb = (a: Rgb, b: Rgb, k: number): Rgb => [lerp(a[0], b[0], k), lerp(a[1], b[1], k), lerp(a[2], b[2], k)];
const lerpPalette = (a: Palette, b: Palette, k: number): Palette => ({
  base: lerpRgb(a.base, b.base, k),
  a: lerpRgb(a.a, b.a, k),
  b: lerpRgb(a.b, b.b, k),
  c: lerpRgb(a.c, b.c, k),
});

export function hex(h: string): Rgb {
  const n = parseInt(h.replace('#', ''), 16);
  return [((n >> 16) & 255) / 255, ((n >> 8) & 255) / 255, (n & 255) / 255];
}

export class Water {
  private gl: WebGL2RenderingContext;
  private update: Program;
  private dropP: Program;
  private render: Program;
  private targets: [Target, Target];
  private simW = 0;
  private simH = 0;
  private raf = 0;
  private start = performance.now();
  private pending: Array<{ x: number; y: number; r: number; s: number }> = [];
  private palette: Palette;
  private from: Palette;
  private to: Palette;
  private blendStart = 0;
  private blendMs = 1;
  private panelFrom = 0;
  private panelTo = 0;
  private panelNow = 0;
  private panelStart = 0;
  private panelMs = 1;
  private panelColor: Rgb = [0, 0, 0];
  private panelGlass = 0;
  private panelWave = 0;
  private panelShape = 0;
  private resizeObs: ResizeObserver;
  private still: boolean;

  /** Returns null when WebGL2 or float render targets are unavailable. */
  static create(canvas: HTMLCanvasElement, palette: Palette): Water | null {
    const gl = canvas.getContext('webgl2', { antialias: false, alpha: false, premultipliedAlpha: false });
    if (!gl || gl.isContextLost() || !gl.getExtension('EXT_color_buffer_float')) return null;
    try {
      return new Water(canvas, gl, palette);
    } catch (e) {
      console.warn('[water] disabled:', e);
      return null;
    }
  }

  private constructor(
    private canvas: HTMLCanvasElement,
    gl: WebGL2RenderingContext,
    palette: Palette,
  ) {
    this.gl = gl;
    this.palette = this.from = this.to = palette;
    this.still = window.matchMedia('(prefers-reduced-motion: reduce)').matches;

    const buf = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, buf);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);

    this.update = this.program(UPDATE, ['s', 'texel']);
    this.dropP = this.program(DROP, ['s', 'center', 'radius', 'strength', 'aspect']);
    this.render = this.program(RENDER, ['s', 'texel', 'res', 'aspect', 't', 'base', 'ca', 'cb', 'cc', 'panelX', 'panel', 'panelGlass', 'panelWave', 'panelShape']);

    this.targets = [this.target(), this.target()];
    this.resize();
    this.resizeObs = new ResizeObserver(() => this.resize());
    this.resizeObs.observe(canvas);
  }

  /** Drop at normalised canvas coords (0..1, y down). Negative strength = impact crater. */
  drop(x: number, y: number, radius = 0.03, strength = -0.6) {
    this.pending.push({ x, y: 1 - y, r: radius, s: strength });
  }

  setPalette(p: Palette, ms = 1400) {
    this.from = this.palette;
    this.to = p;
    this.blendStart = performance.now();
    this.blendMs = ms;
  }

  /** Show (x > 0) or hide (x = 0) the water-drawn left panel, easing over ms. */
  setPanel(x: number, color: Rgb, ms = 900, glass = false) {
    this.panelGlass = glass ? 1 : 0;
    this.panelFrom = this.panelNow;
    this.panelTo = x;
    this.panelColor = color;
    this.panelStart = performance.now();
    this.panelMs = Math.max(1, ms);
  }

  /** Whether the panel's edge moves with the waves (true) or stays straight. */
  setPanelWave(on: boolean) {
    this.panelWave = on ? 1 : 0;
  }

  /** The edge's resting shape (see panelShape in RENDER). */
  setPanelShape(shape: number) {
    this.panelShape = shape;
  }

  run() {
    const loop = () => {
      this.raf = requestAnimationFrame(loop);
      if (document.hidden) return;
      this.frame();
    };
    this.raf = requestAnimationFrame(loop);
  }

  /** Dev aid: min/max height and velocity of the field. */
  stats() {
    const gl = this.gl;
    const px = new Float32Array(this.simW * this.simH * 4);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.targets[0].fbo);
    gl.readPixels(0, 0, this.simW, this.simH, gl.RGBA, gl.FLOAT, px);
    let hMin = Infinity, hMax = -Infinity, vMax = 0, nan = 0;
    for (let i = 0; i < px.length; i += 4) {
      if (!Number.isFinite(px[i])) { nan++; continue; }
      hMin = Math.min(hMin, px[i]);
      hMax = Math.max(hMax, px[i]);
      vMax = Math.max(vMax, Math.abs(px[i + 1]));
    }
    return { simW: this.simW, simH: this.simH, hMin, hMax, vMax, nan };
  }

  destroy() {
    cancelAnimationFrame(this.raf);
    this.resizeObs.disconnect();
    // Free GPU objects but keep the context: the same canvas may be handed to
    // a new Water (remounts, hot reload), and a lost context can't be reused.
    const gl = this.gl;
    for (const t of this.targets) {
      gl.deleteFramebuffer(t.fbo);
      gl.deleteTexture(t.tex);
    }
    for (const p of [this.update, this.dropP, this.render]) gl.deleteProgram(p.prog);
  }

  // -------------------------------------------------------------------------

  private frame() {
    const gl = this.gl;
    const now = performance.now();
    const k = Math.min(1, (now - this.blendStart) / this.blendMs);
    const eased = 1 - Math.pow(1 - k, 3);
    this.palette = lerpPalette(this.from, this.to, eased);

    gl.viewport(0, 0, this.simW, this.simH);
    for (const d of this.pending.splice(0)) {
      this.pass(this.dropP, () => {
        gl.uniform2f(this.dropP.u.center, d.x, d.y);
        gl.uniform1f(this.dropP.u.radius, d.r);
        gl.uniform1f(this.dropP.u.strength, d.s);
        gl.uniform1f(this.dropP.u.aspect, this.simW / this.simH);
      });
    }
    if (!this.still) {
      for (let i = 0; i < 2; i++) {
        this.pass(this.update, () => gl.uniform2f(this.update.u.texel, 1 / this.simW, 1 / this.simH));
      }
    }

    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.viewport(0, 0, this.canvas.width, this.canvas.height);
    gl.useProgram(this.render.prog);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, this.targets[0].tex);
    const u = this.render.u;
    gl.uniform1i(u.s, 0);
    gl.uniform2f(u.texel, 1 / this.simW, 1 / this.simH);
    gl.uniform2f(u.res, this.canvas.width, this.canvas.height);
    gl.uniform1f(u.aspect, this.canvas.width / this.canvas.height);
    gl.uniform1f(u.t, this.still ? 0 : (now - this.start) / 1000);
    gl.uniform3fv(u.base, this.palette.base);
    gl.uniform3fv(u.ca, this.palette.a);
    gl.uniform3fv(u.cb, this.palette.b);
    gl.uniform3fv(u.cc, this.palette.c);
    const pk = Math.min(1, (now - this.panelStart) / this.panelMs);
    const pe = 1 - Math.pow(1 - pk, 4); // ease-out: snaps in, settles gently
    this.panelNow = this.panelFrom + (this.panelTo - this.panelFrom) * pe;
    gl.uniform1f(u.panelX, this.panelNow);
    gl.uniform3fv(u.panel, this.panelColor);
    gl.uniform1f(u.panelGlass, this.panelGlass);
    gl.uniform1f(u.panelWave, this.panelWave);
    gl.uniform1f(u.panelShape, this.panelShape);
    this.draw();
  }

  /** Runs `prog` reading targets[0] and writing targets[1], then swaps. */
  private pass(prog: Program, setUniforms: () => void) {
    const gl = this.gl;
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.targets[1].fbo);
    gl.useProgram(prog.prog);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, this.targets[0].tex);
    gl.uniform1i(prog.u.s, 0);
    setUniforms();
    this.draw();
    this.targets.reverse();
  }

  private draw() {
    const gl = this.gl;
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }

  private resize() {
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    const w = Math.max(1, Math.round(this.canvas.clientWidth * dpr));
    const h = Math.max(1, Math.round(this.canvas.clientHeight * dpr));
    if (w === this.canvas.width && h === this.canvas.height && this.simW) return;
    this.canvas.width = w;
    this.canvas.height = h;
    // The wave field runs at ~half the CSS size: smooth rings, cheap steps.
    const simW = Math.min(720, Math.max(64, Math.round(this.canvas.clientWidth / 2)));
    const simH = Math.max(64, Math.round(simW * (h / w)));
    if (simW !== this.simW || simH !== this.simH) {
      this.simW = simW;
      this.simH = simH;
      for (const t of this.targets) this.allocate(t.tex);
    }
  }

  private allocate(tex: WebGLTexture) {
    const gl = this.gl;
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, this.simW, this.simH, 0, gl.RGBA, gl.HALF_FLOAT, null);
  }

  private target(): Target {
    const gl = this.gl;
    const tex = gl.createTexture()!;
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, 1, 1, 0, gl.RGBA, gl.HALF_FLOAT, null);
    const fbo = gl.createFramebuffer()!;
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);
    return { tex, fbo };
  }

  private program(frag: string, uniforms: string[]): Program {
    const gl = this.gl;
    const compile = (type: number, src: string) => {
      const sh = gl.createShader(type)!;
      gl.shaderSource(sh, src);
      gl.compileShader(sh);
      if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(sh) ?? 'shader');
      return sh;
    };
    const prog = gl.createProgram()!;
    gl.attachShader(prog, compile(gl.VERTEX_SHADER, VERT));
    gl.attachShader(prog, compile(gl.FRAGMENT_SHADER, frag));
    gl.bindAttribLocation(prog, 0, 'p');
    gl.linkProgram(prog);
    if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(prog) ?? 'link');
    const u: Program['u'] = {};
    for (const name of uniforms) u[name] = gl.getUniformLocation(prog, name);
    return { prog, u };
  }
}
