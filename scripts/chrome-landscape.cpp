// Ray traces the chrome landscape behind the site, one depth layer per run.
//   g++ -O3 -march=native -ffast-math -fopenmp chrome-landscape.cpp -o landscape
//   ./landscape LAYER WIDTH HEIGHT SAMPLES > layer.rgba     (raw 8-bit RGBA, straight alpha)
// Layers: valley valley-tall totem thorn bloom blob rings near loop loop-soft
// Everything is procedural: no meshes, textures or photos are read.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>
using namespace std;
typedef float F;
const F PI = 3.14159265f;
struct V { F x, y, z; };
V operator+(V a, V b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
V operator-(V a, V b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
V operator*(V a, F s) { return {a.x*s, a.y*s, a.z*s}; }
V operator*(V a, V b) { return {a.x*b.x, a.y*b.y, a.z*b.z}; }
F dot(V a, V b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
F len(V a) { return sqrtf(dot(a, a)); }
V unit(V a) { return a * (1/len(a)); }
V cross(V a, V b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
V reflect(V d, V n) { return d - n*(2*dot(d, n)); }
F clamp01(F x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
F smooth(F a, F b, F x) { x = clamp01((x-a)/(b-a)); return x*x*(3-2*x); }
F mix(F a, F b, F t) { return a + (b-a)*t; }
V mix(V a, V b, F t) { return a + (b-a)*t; }
F gauss(F x) { return expf(-x*x); }
void turn(F &a, F &b, F t) { F c = cosf(t), s = sinf(t), k = a*c - b*s; b = a*s + b*c; a = k; }

struct Rng { uint32_t s; F operator()() { s ^= s<<13; s ^= s>>17; s ^= s<<5; return (s>>8)*(1.f/16777216); } };
F cell(int x, int y) { uint32_t h = x*374761393u + y*668265263u; h = (h^(h>>13))*1274126177u; return ((h^(h>>16))>>8)*(1.f/16777216); }
F noise(F x, F y) {
  F i = floorf(x), j = floorf(y), u = x-i, v = y-j; int a = (int)i, b = (int)j;
  u = u*u*u*(u*(u*6-15)+10); v = v*v*v*(v*(v*6-15)+10);
  return mix(mix(cell(a,b), cell(a+1,b), u), mix(cell(a,b+1), cell(a+1,b+1), u), v);
}
F fbm(F x, F y, int n) { F s = 0, a = .5f; while (n--) { s += a*noise(x, y); F t = 1.6f*x - 1.2f*y; y = 1.2f*x + 1.6f*y + 3.7f; x = t + 9.1f; a *= .5f; } return s; }
F ridges(F x, F y, int n) {
  F s = 0, a = .55f, w = 1;
  while (n--) { F r = 1 - fabsf(2*noise(x, y)-1); r *= r; s += a*r*w; w = clamp01(r*1.7f); a *= .49f; F t = 1.62f*x - 1.23f*y; y = 1.23f*x + 1.62f*y + 5.3f; x = t + 2.9f; }
  return s;
}

// ---- Landscape -----------------------------------------------------------
const V SUN = unit({-.62f, .47f, -.10f});
F height(F x, F z, int n) {
  F shore = z + 11*(fbm(x*.07f+4, z*.07f, 3)-.5f);
  F m = smooth(30, 74, shore);
  if (m <= 0) return -1;
  F wx = 5*(noise(x*.06f, z*.06f)-.5f), wz = 5*(noise(x*.06f+31, z*.06f+7)-.5f);
  F r = ridges((x+wx)*.034f+7.3f, (z+wz)*.034f+1.9f, n);
  // High walls on both sides, a low open pass right of centre where the copy sits.
  F pass = 1 - .70f*gauss((x/z - .27f)/.27f);
  F lump = noise(x*.031f+2, z*.031f+5);
  return -.9f + m*(1.0f + (21*powf(r, 1.32f) + 7*lump*lump)*pass + z*.016f);
}
V sky(V d) {
  F y = max(d.y, 0.f);
  V c = mix(V{.965f,.972f,.98f}, V{.60f,.665f,.745f}, powf(y, .62f));
  if (d.y > .012f) {
    F k = 1/(d.y+.06f), u = d.x*k, v = d.z*k;
    F q = fbm(u*.55f+3, v*1.05f+8, 7), s = fbm(u*1.9f+q*2.2f, v*.62f-q, 6);
    F cover = smooth(.43f, .73f, q*.72f + s*.36f);
    F lit = clamp01(.60f + 1.7f*(q - fbm(u*.55f+3.13f, v*1.05f+7.95f, 7)) + .38f*s);
    c = mix(c, mix(V{.70f,.735f,.785f}, V{1,1,1}, lit), cover*smooth(.012f, .13f, d.y)*.93f);
  }
  F glow = max(0.f, dot(d, unit({.34f, .11f, .93f})));
  return mix(c, V{1,1,1}, .75f*powf(glow, 14));
}
V haze(V c, V d, F t) { F k = 1 - expf(-powf(t/98, 1.45f)); return mix(c, sky(unit({d.x, .012f, d.z})), k); }
bool terrain(V o, V d, F far, F &t) {
  t = d.z > 1e-3f ? max(0.f, (18-o.z)/d.z) : 0;
  for (int i = 0; i < 900 && t < far; i++) {
    V p = o + d*t; if (p.y > 34 && d.y >= 0) return false;
    F g = p.y - height(p.x, p.z, 7);
    if (g < .0004f*t) {                                      // step back, then bisect onto the slope
      F lo = max(0.f, t-.25f), hi = t;
      for (int k = 0; k < 9; k++) { F m = (lo+hi)*.5f; V q = o + d*m; if (q.y < height(q.x, q.z, 9)) hi = m; else lo = m; }
      t = hi; return true;
    }
    t += min(max(.018f, g*.24f), 2.5f);
  }
  return false;
}
V rock(V p, V d, F t) {
  F e = .0011f*t + .012f;
  F hx = height(p.x+e, p.z, 12) - height(p.x-e, p.z, 12), hz = height(p.x, p.z+e, 12) - height(p.x, p.z-e, 12);
  V n = unit({-hx, 2*e, -hz});
  F strata = fbm(p.x*.9f+p.y*.6f, p.y*1.7f + 6*noise(p.x*.11f, p.z*.11f), 6);
  F snow = smooth(.44f, .70f, n.y + .34f*(fbm(p.x*.7f, p.z*.7f, 5)-.5f) + .006f*p.y);
  V a = mix(V{.31f,.33f,.36f}, V{.66f,.68f,.71f}, strata);
  a = mix(a, V{.93f,.945f,.965f}, snow);
  F sh = 1, s = .25f;
  for (int i = 0; i < 46 && s < 34; i++) { V q = p + SUN*s; F g = q.y - height(q.x, q.z, 6); sh = min(sh, 7*g/s + .15f); if (sh < .02f) break; s += max(.12f, g*.5f); }
  sh = clamp01(sh);
  F dif = max(0.f, dot(n, SUN)), amb = .33f + .25f*n.y;
  V c = a*(.86f*dif*sh) + a*V{.95f,1,1.09f}*amb;
  c = haze(c, d, t);
  return mix(c, V{.94f,.952f,.968f}, .50f*expf(-max(0.f, p.y)*.95f)*smooth(20, 60, t));   // mist on the shore
}

// ---- Chrome forms (signed distance) --------------------------------------
F smin(F a, F b, F k) { F h = max(k-fabsf(a-b), 0.f)/k; return min(a, b) - h*h*k*.25f; }
F torus(V p, F R, F r) { F q = hypotf(p.x, p.z)-R; return hypotf(q, p.y)-r; }

F totem(V p) {
  F y = p.y; V q = p; turn(q.x, q.z, y*.95f);
  F a = atan2f(q.z, q.x), l = hypotf(q.x, q.z), u = clamp01(y/6.1f);
  F r = (.50f - .20f*u + .13f*cosf(y*2.35f+.6f))*(1 + .30f*cosf(3*a)*(1-.45f*u));
  F d = max((l-r)*.50f, fabsf(y-3.05f)-3.05f);
  d = smin(d, len(p-V{0,6.62f,0})-.46f, .30f);
  V b = p; b.y -= .16f; d = smin(d, max(hypotf(b.x,b.z)-1.02f, fabsf(b.y)-.10f)-.06f, .28f);
  d = min(d, torus(p-V{0,.62f,0}, .96f, .045f));
  // A thin ribbon climbs the column in the other direction.
  for (int k = 0; k < 2; k++) { F ph = y*-1.55f + k*PI, R = .93f - .33f*u; d = min(d, max((hypotf(hypotf(p.x-R*cosf(ph), p.z-R*sinf(ph)), 0) - .062f)*.52f, fabsf(y-3.1f)-2.55f)); }
  return d;
}
vector<V> burr; vector<F> burrLen;
F thorn(V p) {
  F l = len(p); turn(p.x, p.z, .30f*l); turn(p.x, p.y, .16f*l);
  F d = l-.60f;
  for (size_t i = 0; i < burr.size(); i++) {
    F t = dot(p, burr[i]);
    F L = burrLen[i], u = clamp01(t/L); V c = burr[i]*min(max(t, 0.f), L);
    d = smin(d, len(p-c) - (.40f*powf(1-u, 1.75f) + .011f), .20f);
  }
  return d*.62f;
}
F petals(V p, int N, F off, F reach, F lift, F wide) {
  F a = atan2f(p.z, p.x)+off, step = 2*PI/N, base = roundf(a/step), l = hypotf(p.x, p.z), d = 9;
  for (int s = -1; s <= 1; s++) {
    F b = a-(base+s)*step; V q{l*cosf(b), p.y, l*sinf(b)};
    F u = clamp01(q.x/reach);
    q.y -= lift*powf(u, 1.6f)*reach - .30f*lift*powf(u, 5)*reach;
    F w = wide*powf(sinf(PI*powf(u, .72f)*.97f+.04f), .75f);
    q.y -= .85f*q.z*q.z;                                 // cupped across its width
    F ox = max(max(q.x-reach, -q.x), 0.f), oz = max(fabsf(q.z)-w, 0.f), oy = max(fabsf(q.y)-.012f, 0.f);
    d = min(d, sqrtf(ox*ox+oz*oz+oy*oy)-.034f);
  }
  return d;
}
F bloom(V p) {
  p.y -= .17f;
  F d = petals(p, 9, 0, 2.35f, .36f, .56f);
  d = min(d, petals(p-V{0,.10f,0}, 8, .3f, 1.78f, .78f, .47f));
  d = min(d, petals(p-V{0,.20f,0}, 6, .1f, 1.22f, 1.40f, .37f));
  d = smin(d, len(p-V{0,.62f,0})-.33f, .1f);
  d = min(d, len(p-V{0,1.62f,0})-.17f);
  return d*.46f;
}
F blob(V p) {
  static const F b[][4] = {{0,0,0,.92f},{1.02f,.50f,.1f,.50f},{1.62f,.98f,.05f,.26f},{-.92f,.62f,-.2f,.46f},{-.55f,-.98f,.2f,.50f},{-.78f,-1.72f,.2f,.27f},{.72f,-.72f,.4f,.52f},{.12f,1.10f,.1f,.44f},{.22f,1.80f,.1f,.24f},{-1.55f,.30f,0,.24f}};
  F d = 9; for (auto &s : b) d = smin(d, len(p-V{s[0],s[1],s[2]})-s[3], .42f);
  d += .022f*sinf(5.2f*p.x+1)*sinf(4.6f*p.y)*sinf(5.f*p.z+2);
  static const F f[][4] = {{2.12f,1.50f,0,.15f},{.34f,2.36f,.1f,.105f},{-1.02f,-2.27f,.2f,.13f},{1.72f,-1.12f,.3f,.19f},{-2.12f,.92f,0,.10f}};
  for (auto &s : f) d = min(d, len(p-V{s[0],s[1],s[2]})-s[3]);
  return d*.8f;
}
F rings(V p) {
  F d = len(p)-.50f, R = 2.35f;
  for (int i = 0; i < 6; i++) {
    V q = p; turn(q.x, q.y, .35f+i*.47f); turn(q.y, q.z, .95f+i*.39f);
    F a = atan2f(q.z, q.x), w = .050f + .085f*(.5f+.5f*cosf(a+i*1.3f));   // each band swells on one side
    F r = hypotf(q.x, q.z)-R, h = hypotf(max(fabsf(r)-.018f, 0.f), max(fabsf(q.y)-w, 0.f))-.026f;
    d = min(d, h*.82f); R -= .29f;
  }
  return d;
}
F nearby(V p) {
  V q = p-V{-.35f,.2f,0}; turn(q.y, q.z, 1.05f); turn(q.x, q.y, .4f);
  F d = torus(q, 1.35f, .30f); return min(d, len(p-V{1.38f,-1.18f,-.2f})-.46f);
}
// Large forms standing far out on the lake.
F lakeforms(V p) {
  V q = p-V{-6.6f,1.1f,33}; turn(q.x, q.z, .42f); F r = hypotf(q.x, q.y)-5.2f, a = atan2f(q.y, q.x);
  turn(r, q.z, a*1.5f); F d = (hypotf(max(fabsf(r)-.40f, 0.f), max(fabsf(q.z)-.07f, 0.f))-.10f)*.55f;
  static const F s[][4] = {{14.2f,31,5.6f,.34f},{16.4f,35,9.2f,.44f},{19.5f,40,6.8f,.42f},{-15.5f,36,7.8f,.45f},{-18.f,42,10.8f,.55f},{27.f,44,10.5f,.55f}};
  for (auto &k : s) { V c = p-V{k[0],0,k[1]}; F u = clamp01(c.y/k[2]); turn(c.x, c.z, c.y*.22f); F w = k[3]*(1-powf(u, 1.7f))+.03f;
    d = min(d, max((max(fabsf(c.x)+.45f*fabsf(c.z), fabsf(c.z)*1.1f)-w)*.42f, c.y-k[2])); }
  static const F o[][4] = {{-6.6f,1.7f,33,1.25f},{-1.6f,3.3f,30,.42f},{.4f,.55f,26,.55f},{-11.5f,6.9f,39,.7f},{10.4f,.7f,29,.7f}};
  for (auto &k : o) d = min(d, len(p-V{k[0],k[1],k[2]})-k[3]);
  return d;
}
typedef F (*Form)(V);
V normal(Form f, V p, F e) { return unit(V{f(p+V{e,0,0})-f(p-V{e,0,0}), f(p+V{0,e,0})-f(p-V{0,e,0}), f(p+V{0,0,e})-f(p-V{0,0,e})}); }
bool march(Form f, V o, V d, F t0, F far, F &t) {
  t = t0;
  for (int i = 0; i < 380 && t < far; i++) { F g = f(o+d*t); if (g < .0003f*max(1.f, t*.6f)) return true; t += g; }
  return false;
}

// Studio around the smaller forms: white sweep, dark horizon, strip boxes, the
// valley's skyline and the gridded floor. Same light as the original silver loop.
V studio(V d, bool floor = true) {
  F X = d.x, Y = d.y, Z = d.z;
  F az = atan2f(X, Z), ridge = .035f + .30f*powf(ridges(az*1.35f+4, .7f, 6), 1.5f);
  F y = Y + .05f*sinf(3*X+Z*2);
  F s = .50f + .34f*tanhf(15*(y-.07f)) + .10f*y;
  s += .33f*gauss((y+.48f)*4) - .14f*gauss((y+.15f)*18) + .28f*gauss((y+.30f)*23);
  s += .30f*gauss((X+.47f)*13)*smooth(-.1f, .2f, Y) + .20f*gauss((X-.72f)*20) - .36f*gauss((y-.63f)*7)*(.6f+.4f*sinf(az*2+1));
  if (Y > 0 && Y < ridge) { F u = Y/ridge; s = mix(.17f + .30f*fbm(az*9, Y*30, 5), .72f, .55f*u*u); }
  if (floor && Y < -.03f) {                                            // floor grid, fading with distance
    F u = X/-Y*1.7f, v = Z/-Y*1.7f, w = .022f+.012f*hypotf(u, v), k = max(gauss((u-roundf(u))/w), gauss((v-roundf(v))/w));
    s += .26f*k*smooth(9, 1.5f, hypotf(u, v));
  }
  s = min(max(s, .055f), 1.04f);
  return {s*.972f - .006f, s*.992f, s*1.018f + .008f};
}

// ---- Triangle mesh for the folded loop -----------------------------------
struct Tri { V a, b, c, na, nb, nc; };
struct Node { V lo, hi; int left, first, count; };
vector<Tri> tris; vector<Node> nodes;
V loopCentre(F t) { F r = 1.56f + .25f*cosf(3*t-.42f) + .08f*cosf(6*t); return {r*cosf(t), .78f*r*sinf(t), .44f*sinf(2*t-.38f)+.21f*cosf(3*t)}; }
V loopPoint(F t, F s) {
  V c = loopCentre(t), g = unit(loopCentre(t+.004f)-loopCentre(t-.004f)), r = unit(cross(g, {0,0,1})), up = cross(r, g);
  F u = .32f*cosf(s), v = (.18f+.05f*cosf(3*t))*sinf(s); turn(u, v, .75f*sinf(t)+t);
  V p = c + r*u + up*v; turn(p.y, p.z, .44f); turn(p.x, p.z, -.20f); turn(p.x, p.y, .23f); return p;
}
int build(int first, int count) {
  int id = nodes.size(); nodes.push_back({}); V lo{1e9f,1e9f,1e9f}, hi = lo*-1;
  for (int i = first; i < first+count; i++) for (V p : {tris[i].a, tris[i].b, tris[i].c}) { lo = {min(lo.x,p.x),min(lo.y,p.y),min(lo.z,p.z)}; hi = {max(hi.x,p.x),max(hi.y,p.y),max(hi.z,p.z)}; }
  Node n{lo, hi, -1, first, count};
  if (count > 4) {
    V e = hi-lo; int ax = e.x > e.y ? (e.x > e.z ? 0 : 2) : (e.y > e.z ? 1 : 2);
    auto key = [ax](const Tri &t) { return ax == 0 ? t.a.x+t.b.x+t.c.x : ax == 1 ? t.a.y+t.b.y+t.c.y : t.a.z+t.b.z+t.c.z; };
    nth_element(tris.begin()+first, tris.begin()+first+count/2, tris.begin()+first+count, [&](const Tri &p, const Tri &q) { return key(p) < key(q); });
    build(first, count/2); n.left = build(first+count/2, count-count/2);  // left child is id+1
  }
  nodes[id] = n; return id;
}
void makeLoop() {
  const int A = 900, B = 220; vector<V> p(A*B), n(A*B);
  for (int i = 0; i < A; i++) for (int j = 0; j < B; j++) {
    F t = 2*PI*i/A, s = 2*PI*j/B; p[i*B+j] = loopPoint(t, s);
    V k = unit(cross(loopPoint(t, s+.01f)-loopPoint(t, s-.01f), loopPoint(t+.01f, s)-loopPoint(t-.01f, s)));
    V c = loopPoint(t, s)-loopPoint(t, s+PI); n[i*B+j] = dot(k, c) < 0 ? k*-1 : k;
  }
  for (int i = 0; i < A; i++) for (int j = 0; j < B; j++) {
    int a = i*B+j, b = i*B+(j+1)%B, c = (i+1)%A*B+(j+1)%B, d = (i+1)%A*B+j;
    tris.push_back({p[a],p[b],p[c],n[a],n[b],n[c]}); tris.push_back({p[a],p[c],p[d],n[a],n[c],n[d]});
  }
  build(0, tris.size());
}
bool hitMesh(V o, V d, F &best, V &n) {
  V inv{1/d.x, 1/d.y, 1/d.z}; int stack[64], sp = 0; stack[sp++] = 0; best = 1e9f;
  while (sp) {
    int id = stack[--sp]; const Node &k = nodes[id];
    V a = (k.lo-o)*inv, b = (k.hi-o)*inv;
    F lo = max(max(min(a.x,b.x), min(a.y,b.y)), min(a.z,b.z)), hi = min(min(max(a.x,b.x), max(a.y,b.y)), max(a.z,b.z));
    if (hi < max(lo, 0.f) || lo > best) continue;
    if (k.left >= 0) { stack[sp++] = id+1; stack[sp++] = k.left; continue; }
    for (int i = k.first; i < k.first+k.count; i++) {
      const Tri &t = tris[i]; V e = t.b-t.a, f = t.c-t.a, q = cross(d, f); F det = dot(e, q); if (fabsf(det) < 1e-12f) continue;
      V s = o-t.a; F u = dot(s, q)/det; if (u < 0 || u > 1) continue;
      V r = cross(s, e); F v = dot(d, r)/det, h = dot(f, r)/det;
      if (v < 0 || u+v > 1 || h < 1e-3f || h > best) continue;
      best = h; n = unit(t.na*(1-u-v) + t.nb*u + t.nc*v);
    }
  }
  return best < 1e8f;
}

// ---- Shading --------------------------------------------------------------
const V SILVER{.955f, .965f, .98f};
V chrome(Form f, V p, V d, F e, int depth) {
  V tint{1,1,1};
  for (int b = 0; b < depth; b++) {
    V n = normal(f, p, e); F c = clamp01(-dot(n, d)); tint = tint*mix(SILVER, V{1,1,1}, powf(1-c, 5));
    d = reflect(d, n); F t; V o = p + n*(e*3);
    if (!march(f, o, d, .004f, 14, t)) break;
    p = o + d*t; tint = tint*.93f;
  }
  return studio(d)*tint;
}
V valley(V o, V d, int depth) {
  F tw = d.y < 0 ? -o.y/d.y : 1e9f, far = min(tw, 235.f), t, tc;
  bool m = terrain(o, d, far, t); if (!m) t = 1e9f;
  if (march(lakeforms, o, d, .02f, min(far, min(t, 62.f)), tc)) {
    V p = o+d*tc, n = normal(lakeforms, p, .004f), r = reflect(d, n);
    V c = depth ? valley(p+n*.03f, r, depth-1) : sky(r);
    // Polished steel: deepen what it mirrors so it reads against the pale lake.
    F l = dot(c, {.3f,.5f,.2f}), k = .09f + .76f*powf(l, 2.1f); k *= 1 - .62f*gauss((r.y-.44f)*4.4f);
    return haze(c*(k/max(l, .02f)), d, tc*.72f);
  }
  if (m) return rock(o+d*t, d, t);
  if (tw < 1e8f) {
    V p = o+d*tw; F a = 1/(1+tw*.07f);
    F e = .03f; auto w = [&](F x, F z) { return fbm(x*.9f+2, z*2.6f, 4)*.030f + fbm(x*.13f, z*.42f, 3)*.09f; };
    V n = unit({(w(p.x-e,p.z)-w(p.x+e,p.z))/(2*e)*a, 1, (w(p.x,p.z-e)-w(p.x,p.z+e))/(2*e)*a});
    V r = reflect(d, n); r.y = fabsf(r.y); F fr = mix(.24f, .84f, powf(1-clamp01(-dot(d, n)), 3));
    V c = depth ? valley(p+V{0,.01f,0}, unit(r), depth-1) : sky(unit(r));
    F depthTone = smooth(3, 40, tw); V bed = mix(V{.86f,.88f,.91f}, V{.91f,.925f,.945f}, depthTone);
    return haze(mix(bed, c, fr), d, tw*.55f);
  }
  return sky(d);
}

struct Shot { V eye, at; F fov, lens; Form form; bool water; bool mesh; };
void sample(const Shot &s, V o, V d, F out[4]) {
  V c{0,0,0}; F a = 0, t;
  if (!s.form && !s.mesh) { c = valley(o, d, 3); a = 1; }
  else if (s.mesh) {
    V n; if (hitMesh(o, d, t, n)) {
      V p = o+d*t; a = 1; V tint{1,1,1};
      for (int b = 0; b < 5; b++) { if (dot(n, d) > 0) n = n*-1; tint = tint*mix(SILVER, V{1,1,1}, powf(1-clamp01(-dot(n, d)), 5)); d = reflect(d, n); V q = p+n*.003f; if (!hitMesh(q, d, t, n)) break; p = q+d*t; tint = tint*.95f; }
      d.y = -d.y; c = studio(d, false)*tint;                 // the loop hangs under its light: dark crown, white belly
    } else {
      F x = d.x/-d.z*10-.03f, y = d.y/-d.z*10+1.615f, q = x*x/2.5f + (y+.14f*-x)*(y+.14f*-x)*10.4f;
      a = .40f*expf(-2.3f*q)*smooth(2.4f, 1.2f, q); c = V{.26f,.30f,.38f};
    }
  } else {
    F tw = s.water && d.y < 0 ? -o.y/d.y : 1e9f;
    if (march(s.form, o, d, 1, min(60.f, tw), t)) { c = chrome(s.form, o+d*t, d, .0012f, 6); a = 1; }
    else if (tw < 60) {
      V p = o+d*tw; F e = .02f; auto w = [](F x, F z) { return fbm(x*1.7f+3, z*4.4f, 4)*.034f; };
      V n = unit({(w(p.x-e,p.z)-w(p.x+e,p.z))/(2*e), 1, (w(p.x,p.z-e)-w(p.x,p.z+e))/(2*e)}), r = reflect(d, n); r.y = fabsf(r.y); r = unit(r);
      if (march(s.form, p+V{0,.004f,0}, r, .004f, 30, t)) { V q = p+r*t; c = chrome(s.form, q, r, .0012f, 4); a = .66f*expf(-q.y*.30f); }
      F k = s.form(p); F contact = .46f*expf(-max(0.f, k)*3.4f)*smooth(1.5f, .2f, k)*(1-a);     // occlusion where it meets the lake
      c = c*a + V{.30f,.34f,.40f}*contact; a += contact; if (a > 0) c = c*(1/a);
    }
  }
  out[0] = c.x*a; out[1] = c.y*a; out[2] = c.z*a; out[3] = a;
}

int main(int argc, char **argv) {
  if (argc < 5) { fprintf(stderr, "usage: %s LAYER WIDTH HEIGHT SAMPLES\n", argv[0]); return 1; }
  string name = argv[1]; int W = atoi(argv[2]), H = atoi(argv[3]), N = atoi(argv[4]);
  for (int i = 0; i < 17; i++) { F y = 1-2*(i+.5f)/17, r = sqrtf(1-y*y), a = i*2.39996f; burr.push_back({r*cosf(a), y, r*sinf(a)}); burrLen.push_back(1.55f + 1.15f*cell(i, 5)); }
  Shot s;                                                    // fov is the vertical field of view
  if (name == "valley") s = {{0,2.5f,0},{0,4.6f,20},58,0,nullptr,false,false};
  else if (name == "valley-tall") s = {{0,2.5f,0},{-1.2f,4.6f,20},72,0,nullptr,false,false};
  else if (name == "totem") s = {{0,2.6f,-17},{0,2.5f,0},33,.02f,totem,true,false};
  else if (name == "thorn") s = {{0,.4f,-14},{0,0,0},25,.03f,thorn,false,false};
  else if (name == "bloom") s = {{0,2.7f,-13},{0,.42f,0},25,.02f,bloom,true,false};
  else if (name == "blob") s = {{0,.3f,-13},{0,0,0},25,.03f,blob,false,false};
  else if (name == "rings") s = {{0,-.4f,-14},{0,0,0},24,.05f,rings,false,false};
  else if (name == "near") s = {{0,.2f,-8},{0,0,0},36,.17f,nearby,false,false};
  else if (name == "loop" || name == "loop-soft") { makeLoop(); s = {{0,0,10},{0,0,0},22.95f,name == "loop" ? .012f : .14f,nullptr,false,true}; }
  else { fprintf(stderr, "unknown layer %s\n", name.c_str()); return 1; }
  // "near" and "loop-soft" focus on the plane where the mid-ground sculptures stand.
  V fw = unit(s.at-s.eye), rt = unit(cross({0,1,0}, fw)), up = cross(fw, rt); if (s.mesh) { rt = {1,0,0}; up = {0,1,0}; }
  F k = tanf(s.fov*PI/360), focus = len(s.at-s.eye); if (name == "near" || name == "loop-soft") focus *= 3;
  vector<uint8_t> img(size_t(W)*H*4);
  #pragma omp parallel for schedule(dynamic, 2)
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
    Rng r{uint32_t(y*W+x)*2654435761u+12345u}; for (int i = 0; i < 4; i++) r();
    F sum[4] = {0,0,0,0}; int g = max(1, (int)lroundf(sqrtf((F)N)));
    for (int i = 0; i < g*g; i++) {
      F u = (x+(i%g+r())/g)/W*2-1, v = 1-(y+(i/g+r())/g)/H*2;
      V d = fw + rt*(u*k*W/H) + up*(v*k); V o = s.eye;
      if (s.lens > 0) { F a = 2*PI*r(), q = s.lens*sqrtf(r()); V off = rt*(q*cosf(a)) + up*(q*sinf(a)); o = o+off; d = d*focus-off; }
      F c[4]; sample(s, o, unit(d), c); for (int j = 0; j < 4; j++) sum[j] += j < 3 ? min(c[j], 1.1f*c[3]) : c[3];
    }
    F a = sum[3]/(g*g); uint8_t *p = &img[(size_t(y)*W+x)*4];
    for (int j = 0; j < 3; j++) p[j] = a > 0 ? (uint8_t)(255*clamp01(sum[j]/sum[3]) + r()*.99f) : 0;
    p[3] = (uint8_t)lroundf(255*clamp01(a));
  }
  fwrite(img.data(), 1, img.size(), stdout);
}
