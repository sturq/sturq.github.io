// Six chrome meshes in place of the ray traced stills. The stills stay in the page:
// they show while this loads, for reduced motion, and on devices that cannot keep up.
// ?scene=3d skips the device and speed checks, ?scene=2d keeps the stills.
const space = document.querySelector('.space');
const reduced = matchMedia('(prefers-reduced-motion: reduce)');
const asked = new URLSearchParams(location.search).get('scene');
const LATCH = 'sturq-scene';

// Same cameras as scripts/chrome-landscape.cpp, listed in the order of assets/scene.mesh.
// spin: radians per second, sway: [radians, speed], look: reach of the pointer, water: [shadow radius, strength, how fast the reflection tears],
// fill: how much soft light reaches folds that mirror the form itself.
const FORMS = [
  {name: 'rings', eye: [0, -.4, -14], at: [0, 0, 0], fov: 24, max: 900, spin: .10, sway: [.16, .31], look: .30, scroll: 1.1},
  {name: 'totem', eye: [0, 2.6, -17], at: [0, 2.5, 0], fov: 33, max: 720, spin: .14, sway: [0, 0], look: .30, scroll: -1.6, water: [1.0, .46, .075]},
  {name: 'thorn', eye: [0, .4, -14], at: [0, 0, 0], fov: 25, max: 900, spin: -.11, sway: [.22, .23], look: .34, scroll: 1.3},
  {name: 'bloom', eye: [0, 2.7, -13], at: [0, .42, 0], fov: 25, max: 1100, spin: .08, sway: [0, 0], look: .26, scroll: 1.0, water: [.5, .26, .17], fill: .55},
  {name: 'blob', eye: [0, .3, -13], at: [0, 0, 0], fov: 25, max: 900, spin: .12, sway: [.14, .27], look: .34, scroll: -1.2},
  {name: 'near', eye: [0, .2, -8], at: [0, 0, 0], fov: 36, max: 320, spin: 0, sway: [.16, .35], look: .16, scroll: .25},
];

const NOISE = `
float cell(ivec2 p) { uint h = uint(p.x)*374761393u + uint(p.y)*668265263u; h = (h^(h>>13))*1274126177u; return float((h^(h>>16))>>8)/16777216.; }
float noise(vec2 p) {
  ivec2 i = ivec2(floor(p)); vec2 f = fract(p); f = f*f*f*(f*(f*6.-15.)+10.);
  return mix(mix(cell(i), cell(i+ivec2(1,0)), f.x), mix(cell(i+ivec2(0,1)), cell(i+ivec2(1,1)), f.x), f.y);
}`;
const HEAD = '#version 300 es\nprecision highp float; precision highp int;\n';

// The studio the stills were lit with, drawn once into a cube map.
const STUDIO_V = HEAD + 'out vec2 q; void main() { q = vec2(gl_VertexID&1, gl_VertexID>>1)*4.-1.; gl_Position = vec4(q, 0, 1); }';
const STUDIO_F = HEAD + NOISE + `
in vec2 q; out vec4 color; uniform int face;
float gauss(float x) { return exp(-x*x); }
float fbm(vec2 p) { float s = 0., a = .5; for (int i = 0; i < 5; i++) { s += a*noise(p); p = vec2(1.6*p.x-1.2*p.y+9.1, 1.2*p.x+1.6*p.y+3.7); a *= .5; } return s; }
float ridges(vec2 p) {
  float s = 0., a = .55, w = 1.;
  for (int i = 0; i < 6; i++) { float r = 1.-abs(2.*noise(p)-1.); r *= r; s += a*r*w; w = clamp(r*1.7, 0., 1.); a *= .49; p = vec2(1.62*p.x-1.23*p.y+2.9, 1.23*p.x+1.62*p.y+5.3); }
  return s;
}
void main() {
  vec3 d = face == 0 ? vec3(1,-q.y,-q.x) : face == 1 ? vec3(-1,-q.y,q.x) : face == 2 ? vec3(q.x,1,q.y) : face == 3 ? vec3(q.x,-1,-q.y) : face == 4 ? vec3(q.x,-q.y,1) : vec3(-q.x,-q.y,-1);
  d = normalize(d); float X = d.x, Y = d.y, Z = d.z;
  float az = atan(X, Z), ridge = .035 + .30*pow(ridges(vec2(az*1.35+4., .7)), 1.5);
  float y = Y + .05*sin(3.*X+Z*2.);
  float s = .50 + .34*tanh(15.*(y-.07)) + .10*y;
  s += .33*gauss((y+.48)*4.) - .14*gauss((y+.15)*18.) + .28*gauss((y+.30)*23.);
  s += .30*gauss((X+.47)*13.)*smoothstep(-.1, .2, Y) + .20*gauss((X-.72)*20.) - .36*gauss((y-.63)*7.)*(.6+.4*sin(az*2.+1.));
  if (Y > 0. && Y < ridge) { float u = Y/ridge; s = mix(.17 + .30*fbm(vec2(az*9., Y*30.)), .72, .55*u*u); }
  if (Y < -.03) {
    vec2 g = vec2(X, Z)/-Y*1.7; float r = length(g), w = .022+.012*r; vec2 k = abs(g-round(g))/w;
    s += .26*max(gauss(k.x), gauss(k.y))*(1.-smoothstep(1.5, 9., r));
  }
  s = clamp(s, .055, 1.04);
  color = vec4(s*.972-.006, s*.992, s*1.018+.008, 1);
}`;

const CHROME_V = HEAD + `
layout(location=0) in vec3 place; layout(location=1) in vec2 facing; layout(location=2) in vec2 opening; layout(location=3) in float open;
uniform vec3 lo, size, eye, right, up, ahead; uniform vec2 lens; uniform mat3 turn; uniform float side, shade, time;
out vec3 p, n, b, seen; out float o;
vec3 unfold(vec2 e) { e = e*2.-1.; vec3 v = vec3(e, 1.-abs(e.x)-abs(e.y)); if (v.z < 0.) v.xy = (1.-abs(v.yx))*vec2(v.x < 0. ? -1. : 1., v.y < 0. ? -1. : 1.); return normalize(v); }
void main() {
  if (shade > .5) { p = vec3(gl_VertexID&1, 0, gl_VertexID>>1)*vec3(16,0,16) - vec3(8,0,8); n = b = vec3(0,1,0); o = 1.; seen = p; }
  else { p = turn*(lo + size*place); n = turn*unfold(facing); b = turn*unfold(opening); o = open; seen = vec3(p.x, p.y*side, p.z); if (side < 0.) seen.x += min(p.y, 1.)*(.10*sin(p.y*17.+time*.7) + .07*sin(p.y*41.-time*.9)); }
  vec3 v = seen - eye; float z = dot(v, ahead);
  gl_Position = vec4(dot(v, right)*lens.x, dot(v, up)*lens.y, (z*1.02-2.02), z);
}`;
const CHROME_F = HEAD + NOISE + `
in vec3 p, n, b, seen; in float o; out vec4 color;
uniform samplerCube studio; uniform vec3 eye; uniform float side, shade, time; uniform vec3 water; uniform float fill;
const vec3 SUN = normalize(vec3(-.62, .47, -.10));
float ripple(vec2 q) { q = vec2(q.x*1.7+3., q.y*4.4+time*.10); return .5*noise(q) + .25*noise(q*2.+7.) + .125*noise(q*4.+3.); }
// Darkening on the lake where a form meets or hangs over it.
float contact(vec2 q) { float k = max(length(q)-water.x, 0.); return water.y*exp(-k*2.6)*(1.-smoothstep(.3, 2.4, k)); }
void main() {
  const vec3 dusk = vec3(.30, .34, .40);
  if (shade > .5) { float a = contact(p.xz); color = vec4(dusk*a, a); return; }
  vec3 from = vec3(eye.x, eye.y*side, eye.z), d = normalize(p - from), m = normalize(n);
  float facing = clamp(-dot(d, m), 0., 1.);
  vec3 r = reflect(d, m), w = normalize(b);
  float tilt = 0.; vec2 q = vec2(0);
  if (side < 0.) {
    if (p.y < 0.) discard;
    q = eye.xz + (seen.xz-eye.xz)*eye.y/(eye.y-seen.y);
    tilt = (ripple(q+vec2(0,.02)) - ripple(q-vec2(0,.02)))/.04;
    r = normalize(r + vec3(0, tilt*.16, 0));
  }
  // A cone around the open direction decides whether the mirror sees the studio or the form itself.
  float edge = sqrt(max(0., 1.-o)), clear = smoothstep(edge-.42, edge+.22, dot(r, w));
  vec3 tint = mix(vec3(.955, .965, .98), vec3(1), pow(1.-facing, 5.));
  vec3 far = texture(studio, r).rgb, self = texture(studio, reflect(r, normalize(w - r*.6))).rgb; self = mix(self, vec3(.60, .65, .73), fill)*(.55+.25*fill+.30*o);
  vec3 c = tint*mix(self, far, clear);
  c += .35*clear*pow(max(dot(r, SUN), 0.), 260.);
  c = min(c, 1.);
  float a = 1.;
  if (side < 0.) {
    float streak = .6*noise(vec2(q.x*2.1, q.y*13.+time*.2)) + .4*noise(vec2(q.x*4.7+5., q.y*29.-time*.3));
    float torn = smoothstep(-.09, .09, streak - .23 - min(p.y*water.z, .36));
    a = .66*exp(-p.y*.30)*torn; float s = contact(q)*(1.-a);
    color = vec4(c*a + dusk*s, a+s); return;
  }
  color = vec4(c, a);
}`;

// True once frames stay slow: after a warm-up, two windows in a row under about 26 per second.
// One long gap (a sleeping laptop, a debugger) closes its window but cannot decide alone.
export function slowness({warmup = 1500, span = 2000, slow = 38, strikes = 2} = {}) {
  let from = 0, last = 0, frames = 0, bad = 0;
  return {
    pause() { from = last = 0; bad = 0; },
    tick(now) {
      if (!last) { last = now; from = now + warmup; frames = 0; return false; }
      last = now;
      if (now < from) return false;
      if (!frames++) { from = now; return false; }
      if (now - from < span) return false;
      bad = (now - from)/(frames - 1) > slow ? bad + 1 : 0;
      from = now; frames = 1;
      return bad >= strikes;
    },
  };
}

function capable() {
  if (asked === '3d') return true;
  try { if (sessionStorage.getItem(LATCH) === '2d') return false; } catch {}
  return !navigator.connection?.saveData && !(navigator.deviceMemory <= 2) && !(navigator.hardwareConcurrency <= 2);
}

function decode(buffer) {
  let at = 0; const view = new DataView(buffer), bytes = new Uint8Array(buffer);
  const stream = n => {
    const v = new Uint16Array(n); let last = 0;
    for (let i = 0; i < n; i++) { const z = bytes[at+i]<<8 | bytes[at+n+i]; last = last + (z>>1 ^ -(z&1)) & 65535; v[i] = last; }
    at += 2*n; return v;
  };
  const three = () => [0, 0, 0].map(() => { const f = view.getFloat32(at, true); at += 4; return f; });
  return FORMS.map(() => {
    const count = view.getUint32(at, true), indices = view.getUint32(at+4, true); at += 8;
    const lo = three(), size = three(), columns = Array.from({length: 8}, () => stream(count));
    const data = new Uint16Array(count*8), scale = [16383, 16383, 16383, 8190, 8190, 254, 254, 255];
    columns.forEach((c, k) => { for (let i = 0; i < count; i++) data[i*8+k] = Math.round(c[i]/scale[k]*65535); });
    return {lo, size, data, index: stream(indices)};
  });
}

const sub = (a, b) => a.map((v, i) => v - b[i]);
const cross = (a, b) => [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]];
const unit = a => { const l = Math.hypot(...a); return a.map(v => v/l); };

function program(gl, vertex, fragment) {
  const p = gl.createProgram();
  for (const [type, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
    const s = gl.createShader(type); gl.shaderSource(s, source); gl.compileShader(s); gl.attachShader(p, s);
  }
  gl.linkProgram(p);
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p) || 'shader');
  const at = {};
  for (let i = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS); i--;) { const {name} = gl.getActiveUniform(p, i); at[name] = gl.getUniformLocation(p, name); }
  return {p, at};
}

function studio(gl) {
  const SIZE = 512, {p, at} = program(gl, STUDIO_V, STUDIO_F), map = gl.createTexture(), target = gl.createFramebuffer();
  gl.bindTexture(gl.TEXTURE_CUBE_MAP, map);
  gl.texStorage2D(gl.TEXTURE_CUBE_MAP, 10, gl.RGBA8, SIZE, SIZE);
  gl.texParameteri(gl.TEXTURE_CUBE_MAP, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
  gl.bindFramebuffer(gl.FRAMEBUFFER, target); gl.viewport(0, 0, SIZE, SIZE); gl.useProgram(p);
  for (let f = 0; f < 6; f++) {
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_CUBE_MAP_POSITIVE_X+f, map, 0);
    gl.uniform1i(at.face, f); gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
  gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.deleteFramebuffer(target); gl.deleteProgram(p);
  gl.generateMipmap(gl.TEXTURE_CUBE_MAP);
}

let stop = null, starting = false;

async function start() {
  if (stop || starting || reduced.matches || asked === '2d' || !capable()) return;
  starting = true;
  let gl;
  try {
    // One hidden canvas draws every form; each canvas in the page only receives its own tile.
    const sheet = document.createElement('canvas');
    gl = sheet.getContext('webgl2', {alpha: true, antialias: true, powerPreference: 'low-power', failIfMajorPerformanceCaveat: asked !== '3d'});
    if (!gl || !self.DecompressionStream) throw new Error('no WebGL 2');
    const file = await fetch('/assets/scene.mesh?v=1');
    if (!file.ok) throw new Error('no meshes');
    const meshes = decode(await new Response(file.body.pipeThrough(new DecompressionStream('gzip'))).arrayBuffer());
    if (reduced.matches) throw new Error('reduced motion');
    run(gl, sheet, meshes);
  } catch { gl?.getExtension('WEBGL_lose_context')?.loseContext(); }   // the stills are still up
  starting = false;
}

function run(gl, sheet, meshes) {
  studio(gl);
  const {p, at} = program(gl, CHROME_V, CHROME_F), blank = gl.createVertexArray();
  gl.useProgram(p); gl.enable(gl.DEPTH_TEST); gl.disable(gl.BLEND);
  const parts = FORMS.map((form, i) => {
    const {lo, size, data, index} = meshes[i], vao = gl.createVertexArray();
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, index, gl.STATIC_DRAW);
    [[3, 0], [2, 6], [2, 10], [1, 14]].forEach(([n, offset], k) => { gl.enableVertexAttribArray(k); gl.vertexAttribPointer(k, n, gl.UNSIGNED_SHORT, true, 16, offset); });
    const ahead = unit(sub(form.at, form.eye)), right = unit(cross([0, 1, 0], ahead)), up = cross(ahead, right);
    const box = space.querySelector('img.' + form.name), canvas = document.createElement('canvas');
    canvas.className = form.name; canvas.width = box.width; canvas.height = box.height;
    return {form, lo, size, vao, count: index.length, ahead, right, up, box, canvas, pen: canvas.getContext('2d'), near: true, w: 0, h: 0};
  });

  let id = 0, drawn = 0, t = 0, pose = '', x = 0, y = 0, scroll = 0, fresh = true;
  const watch = slowness();

  function measure() {
    const k = Math.min(devicePixelRatio || 1, 2)*1.1; let left = 0, top = 0, row = 0, wide = 0;
    parts.forEach((part, i) => {
      const {offsetWidth: w, offsetHeight: h} = part.box, s = Math.min(k, part.form.max/Math.max(1, w));
      part.w = Math.max(1, Math.round(w*s)); part.h = Math.max(1, Math.round(h*s));
      if (i === 3) { top = row + 2; left = row = 0; }
      part.left = left; part.top = top; left += part.w + 2; row = Math.max(row, part.h); wide = Math.max(wide, left);
    });
    sheet.width = wide; sheet.height = top + row; fresh = true;
  }

  function fit() { for (const {canvas, w, h} of parts) { if (canvas.width !== w) canvas.width = w; if (canvas.height !== h) canvas.height = h; } }
  function draw() {
    gl.viewport(0, 0, sheet.width, sheet.height); gl.clearColor(0, 0, 0, 0); gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
    gl.uniform1f(at.time, t);
    for (const part of parts) {
      if (!part.near) continue;
      const {form} = part, yaw = form.spin*t + (form.spin ? 0 : form.sway[0]*Math.sin(form.sway[1]*t)) + x*form.look + scroll*form.scroll;
      const pitch = form.water ? 0 : form.sway[0]*Math.sin(form.sway[1]*t) - y*form.look*.6;   // forms on the lake stay level
      const c = Math.cos(yaw), s = Math.sin(yaw), a = Math.cos(pitch), b = Math.sin(pitch), lens = 1/Math.tan(form.fov*Math.PI/360);
      gl.viewport(part.left, sheet.height-part.top-part.h, part.w, part.h);
      gl.uniformMatrix3fv(at.turn, false, [c, b*s, -a*s, 0, a, b, s, -b*c, a*c]);
      gl.uniform2f(at.lens, lens*part.h/part.w, lens);
      for (const [name, v] of [['lo', part.lo], ['size', part.size], ['eye', form.eye], ['ahead', part.ahead], ['right', part.right], ['up', part.up]]) gl.uniform3fv(at[name], v);
      gl.uniform1f(at.fill, form.fill ?? .4);
      if (form.water) {
        gl.uniform3fv(at.water, form.water); gl.uniform1f(at.shade, 1); gl.uniform1f(at.side, 1);
        gl.bindVertexArray(blank); gl.depthMask(false); gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4); gl.depthMask(true);
      }
      gl.uniform1f(at.shade, 0); gl.bindVertexArray(part.vao);
      for (const side of form.water ? [-1, 1] : [1]) { gl.uniform1f(at.side, side); gl.drawElements(gl.TRIANGLES, part.count, gl.UNSIGNED_SHORT, 0); }
    }
    fit();
    for (const {near, pen, left, top, w, h} of parts) if (near) { pen.clearRect(0, 0, w, h); pen.drawImage(sheet, left, top, w, h, 0, 0, w, h); }
  }

  function frame(now) {
    id = requestAnimationFrame(frame);
    if (asked !== '3d' && watch.tick(now)) {
      try { sessionStorage.setItem(LATCH, '2d'); } catch {}
      stop(); return;
    }
    // camera.js already smooths the pointer and the scroll position.
    const css = space.style, next = ['--x', '--y', '--scroll'].map(v => css.getPropertyValue(v)).join();
    if (!fresh && next === pose && now - drawn < 30) return;       // 30 a second is plenty for the slow drift
    t += Math.min(now - (drawn || now), 100)/1000; drawn = now; pose = next; fresh = false;
    [x, y, scroll] = next.split(',').map(Number);
    draw();
  }
  function wake() { cancelAnimationFrame(id); watch.pause(); drawn = 0; if (!document.hidden) id = requestAnimationFrame(frame); }

  const seen = new IntersectionObserver(all => all.forEach(e => { parts.find(q => q.box === e.target).near = e.isIntersecting; fresh = true; }));
  const sized = new ResizeObserver(() => { measure(); });
  const lost = e => { e.preventDefault(); stop?.(); };
  stop = () => {
    stop = null; cancelAnimationFrame(id); seen.disconnect(); sized.disconnect();
    document.removeEventListener('visibilitychange', wake); sheet.removeEventListener('webglcontextlost', lost);
    delete space.dataset.scene; parts.forEach(q => { q.canvas.remove(); q.box.style.visibility = ''; });
    gl.getExtension('WEBGL_lose_context')?.loseContext(); sheet.width = sheet.height = 1;
  };
  measure(); draw();
  if (gl.getError() || gl.isContextLost()) { stop(); return; }
  for (const part of parts) {
    part.box.after(part.canvas); part.box.style.visibility = 'hidden'; seen.observe(part.box); sized.observe(part.box);
    // Same drift as the still it replaces, in step with it.
    const [a] = part.box.getAnimations(), [b] = part.canvas.getAnimations(); if (a && b) b.startTime = a.startTime;
  }
  space.dataset.scene = '3d';
  sheet.addEventListener('webglcontextlost', lost);
  document.addEventListener('visibilitychange', wake);
  wake();
}

reduced.addEventListener('change', () => reduced.matches ? stop?.() : start());
if (document.readyState === 'complete') start(); else addEventListener('load', start, {once: true});
