// Turns the ray traced sculptures into triangle meshes for sculptures.js.
//   g++ -O3 -march=native -ffast-math -fopenmp -I MESHOPT/src chrome-meshes.cpp MESHOPT/src/*.cpp -o meshes
//   ./meshes > sculptures.raw && gzip -9n < sculptures.raw > ../assets/scene.mesh
// MESHOPT is a checkout of github.com/zeux/meshoptimizer. The shapes are the distance
// fields of chrome-landscape.cpp, so the meshes and the still images always match.
#define main render_layers
#include "chrome-landscape.cpp"
#undef main
#include <cstring>
#include "meshoptimizer.h"

struct Item { const char *name; Form f; V lo, hi; F cell; int tris; };
vector<uint8_t> out;
void raw(const void *p, size_t n) { auto b = (const uint8_t*)p; out.insert(out.end(), b, b+n); }
// Delta, zigzag, then high and low bytes apart: small once gzipped.
void stream(const vector<uint16_t> &v) {
  vector<uint8_t> hi, lo; uint16_t last = 0;
  for (uint16_t x : v) { int16_t d = x-last; last = x; uint16_t z = uint16_t(d*2) ^ uint16_t(d>>15); hi.push_back(z>>8); lo.push_back(z&255); }
  raw(hi.data(), hi.size()); raw(lo.data(), lo.size());
}
void oct(V n, F q, uint16_t &u, uint16_t &v) {
  n = n*(1/(fabsf(n.x)+fabsf(n.y)+fabsf(n.z))); F x = n.x, y = n.y;
  if (n.z < 0) { x = (1-fabsf(n.y))*(n.x < 0 ? -1 : 1); y = (1-fabsf(n.x))*(n.y < 0 ? -1 : 1); }
  u = lroundf((x*.5f+.5f)*q); v = lroundf((y*.5f+.5f)*q);
}

void mesh(const Item &m) {
  const int B = 8; F h = m.cell; V s = m.hi-m.lo;
  int bx = ceilf(s.x/h/B), by = ceilf(s.y/h/B), bz = ceilf(s.z/h/B), nx = bx*B+1, ny = by*B+1, nz = bz*B+1;
  auto at = [&](int x, int y, int z) { return (size_t(z)*ny+y)*nx+x; };
  auto pt = [&](F x, F y, F z) { return m.lo + V{x, y, z}*h; };
  vector<F> g(size_t(nx)*ny*nz, 1.f);
  #pragma omp parallel for schedule(dynamic) collapse(2)
  for (int k = 0; k < bz; k++) for (int j = 0; j < by; j++) for (int i = 0; i < bx; i++) {
    if (m.f(pt((i+.5f)*B, (j+.5f)*B, (k+.5f)*B)) > h*B) continue;           // fields never overstate the distance
    // Blocks share faces, so each also fills its upper faces with the same values.
    for (int z = k*B; z <= k*B+B; z++) for (int y = j*B; y <= j*B+B; y++) for (int x = i*B; x <= i*B+B; x++) {
      F v = m.f(pt(x, y, z));
      #pragma omp atomic write
      g[at(x, y, z)] = v;
    }
  }
  // Surface nets, then a few Newton steps onto the exact surface.
  vector<int> id(size_t(nx)*ny*nz, -1); vector<V> P; vector<unsigned> I;
  for (int z = 0; z+1 < nz; z++) for (int y = 0; y+1 < ny; y++) for (int x = 0; x+1 < nx; x++) {
    F c[8]; int in = 0; for (int q = 0; q < 8; q++) { c[q] = g[at(x+(q&1), y+(q>>1&1), z+(q>>2))]; in += c[q] < 0; }
    if (in == 0 || in == 8) continue;
    V sum{0,0,0}; int n = 0;
    for (int a = 0; a < 8; a++) for (int b = 1; b < 8; b <<= 1) if (!(a&b) && (c[a] < 0) != (c[a|b] < 0)) {
      F t = c[a]/(c[a]-c[a|b]); V e{F(a&1), F(a>>1&1), F(a>>2)}; (b == 1 ? e.x : b == 2 ? e.y : e.z) = t; sum = sum+e; n++;
    }
    id[at(x, y, z)] = P.size(); P.push_back(pt(x, y, z) + sum*(h/n));
  }
  auto quad = [&](int a, int b, int c, int d, bool flip) { if (min(min(a,b), min(c,d)) < 0) return; if (flip) swap(b, d); for (int v : {a,b,c,a,c,d}) I.push_back(v); };
  for (int z = 1; z+1 < nz; z++) for (int y = 1; y+1 < ny; y++) for (int x = 1; x+1 < nx; x++) {
    bool o = g[at(x,y,z)] < 0;
    if (o != (g[at(x+1,y,z)] < 0)) quad(id[at(x,y-1,z-1)], id[at(x,y,z-1)], id[at(x,y,z)], id[at(x,y-1,z)], !o);
    if (o != (g[at(x,y+1,z)] < 0)) quad(id[at(x-1,y,z-1)], id[at(x-1,y,z)], id[at(x,y,z)], id[at(x,y,z-1)], !o);
    if (o != (g[at(x,y,z+1)] < 0)) quad(id[at(x-1,y-1,z)], id[at(x,y-1,z)], id[at(x,y,z)], id[at(x-1,y,z)], !o);
  }
  vector<F>().swap(g); vector<int>().swap(id);
  auto grad = [&](V p) { F e = .0012f; return V{m.f(p+V{e,0,0})-m.f(p-V{e,0,0}), m.f(p+V{0,e,0})-m.f(p-V{0,e,0}), m.f(p+V{0,0,e})-m.f(p-V{0,0,e})}*(1/(2*e)); };
  vector<V> N(P.size());
  #pragma omp parallel for
  for (size_t i = 0; i < P.size(); i++) {
    V p = P[i];
    for (int k = 0; k < 4; k++) { V d = grad(p); F l = dot(d, d); if (l < 1e-4f) break; V st = d*(m.f(p)/l); F w = len(st); p = p - st*(w > h*.4f ? h*.4f/w : 1); }
    if (len(p-P[i]) < h) P[i] = p;
    V d = grad(P[i]); F l = len(d); N[i] = l > 1e-5f ? d*(1/l) : V{0,1,0};
  }
  F w[3] = {.35f,.35f,.35f}, err; vector<unsigned> S(I.size());
  S.resize(meshopt_simplifyWithAttributes(S.data(), I.data(), I.size(), &P[0].x, P.size(), sizeof(V), &N[0].x, sizeof(V), w, 3, nullptr, m.tris*3, .05f, meshopt_SimplifyPrune, &err));
  meshopt_optimizeVertexCache(S.data(), S.data(), S.size(), P.size());
  vector<unsigned> R(P.size()); size_t n = meshopt_optimizeVertexFetchRemap(R.data(), S.data(), S.size(), P.size());
  meshopt_remapIndexBuffer(S.data(), S.data(), S.size(), R.data());
  vector<V> p(n), q(n); meshopt_remapVertexBuffer(p.data(), P.data(), P.size(), sizeof(V), R.data()); meshopt_remapVertexBuffer(q.data(), N.data(), N.size(), sizeof(V), R.data());
  if (n > 65535) { fprintf(stderr, "%s: too many vertices\n", m.name); exit(1); }
  // Winding check, then how open each point is and which way it opens.
  int bad = 0; for (size_t i = 0; i < S.size(); i += 3) bad += dot(cross(p[S[i+1]]-p[S[i]], p[S[i+2]]-p[S[i]]), q[S[i]]+q[S[i+1]]+q[S[i+2]]) < 0;
  V lo = p[0], hi = p[0]; for (V v : p) { lo = {min(lo.x,v.x),min(lo.y,v.y),min(lo.z,v.z)}; hi = {max(hi.x,v.x),max(hi.y,v.y),max(hi.z,v.z)}; }
  V sz = hi-lo; vector<uint16_t> a[8]; for (auto &v : a) v.resize(n);
  #pragma omp parallel for schedule(dynamic, 64)
  for (size_t i = 0; i < n; i++) {
    V nn = q[i], t = unit(cross(nn, fabsf(nn.x) > .6f ? V{0,1,0} : V{1,0,0})), b = cross(nn, t), bent{0,0,0}; int open = 0; const int K = 160;
    for (int k = 0; k < K; k++) {
      F u = (k+.5f)/K, r = sqrtf(u), f = k*2.39996f, T; V d = unit(t*(r*cosf(f)) + b*(r*sinf(f)) + nn*sqrtf(1-u));
      if (!march(m.f, p[i]+nn*.006f, d, .004f, 5, T)) { open++; bent = bent+d; }
    }
    V c = (p[i]-lo)*V{1/sz.x,1/sz.y,1/sz.z}; a[0][i] = lroundf(c.x*16383); a[1][i] = lroundf(c.y*16383); a[2][i] = lroundf(c.z*16383);
    oct(nn, 8190, a[3][i], a[4][i]); oct(len(bent) > .01f ? unit(bent) : nn, 254, a[5][i], a[6][i]); a[7][i] = 255*open/K;
  }
  uint32_t head[2] = {uint32_t(n), uint32_t(S.size())}; raw(head, 8); raw(&lo, 12); raw(&sz, 12);
  for (auto &v : a) stream(v);
  stream(vector<uint16_t>(S.begin(), S.end()));
  fprintf(stderr, "%-6s %8zu -> %6zu triangles, %6zu vertices, error %.4f, flipped %d, box %.2f %.2f %.2f + %.2f %.2f %.2f\n", m.name, I.size()/3, S.size()/3, n, err, bad, lo.x, lo.y, lo.z, sz.x, sz.y, sz.z);
}

int main() {
  for (int i = 0; i < 17; i++) { F y = 1-2*(i+.5f)/17, r = sqrtf(1-y*y), a = i*2.39996f; burr.push_back({r*cosf(a), y, r*sinf(a)}); burrLen.push_back(1.55f + 1.15f*cell(i, 5)); }
  // Order matters: sculptures.js reads the meshes in this order.
  const Item all[] = {
    {"rings",  rings,  {-2.6f,-2.6f,-2.6f}, {2.6f,2.6f,2.6f}, .0135f, 20000},
    {"totem",  totem,  {-1.2f,-.1f,-1.2f},  {1.2f,7.2f,1.2f}, .0135f, 20000},
    {"thorn",  thorn,  {-2.9f,-2.9f,-2.9f}, {2.9f,2.9f,2.9f}, .0135f, 16000},
    {"bloom",  bloom,  {-2.6f,-.1f,-2.6f},  {2.6f,2.3f,2.6f}, .0135f, 26000},
    {"blob",   blob,   {-2.5f,-2.6f,-1.4f}, {2.5f,2.6f,1.4f}, .02f,   12000},
    {"near",   nearby, {-2.2f,-2.f,-1.9f},  {2.1f,2.1f,1.9f}, .02f,    5000},
  };
  for (auto &m : all) mesh(m);
  fwrite(out.data(), 1, out.size(), stdout);
}
