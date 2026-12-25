// Da una mappa di luce ai puntini: punti toni.f32 W H puntini.bin > sfondo.ppm
// toni.f32: per ogni pixel tre float (luce 0..1, e due valori u,v che servono all'animazione). puntini.bin: x y raggio opacita' u v
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using namespace std;
int main(int, char **v) {
  int W = atoi(v[2]), H = atoi(v[3]); vector<float> T((size_t)W * H * 3); FILE *f = fopen(v[1], "rb"); if (!f || fread(T.data(), 4, T.size(), f) != T.size()) return 1;
  mt19937_64 g(7); uniform_real_distribution<double> R(0, 1); const double CELL = 1.3; int GW = W / CELL + 2, GH = H / CELL + 2;
  struct P { float x, y; }; vector<P> p; vector<int> grid((size_t)GW * GH, -1);
  for (long n = 0; n < 34000000L; n++) {
    double x = R(g) * W, y = R(g) * H, t = T[((size_t)(int)y * W + (int)x) * 3]; if (t <= 1e-5) continue;
    double d = clamp(2.15 / sqrt(t), 1.9, 60.) * (.8 + .4 * R(g)); int gx = x / CELL, gy = y / CELL, k = d / CELL + 1; bool ok = grid[(size_t)gy * GW + gx] < 0;
    for (int j = max(0, gy - k); ok && j <= min(GH - 1, gy + k); j++) for (int i = max(0, gx - k); i <= min(GW - 1, gx + k); i++) {
      int e = grid[(size_t)j * GW + i]; if (e >= 0 && hypot(p[e].x - x, p[e].y - y) < d) { ok = false; break; } }
    if (ok) { grid[(size_t)gy * GW + gx] = p.size(); p.push_back({(float)x, (float)y}); }
  }
  vector<float> A((size_t)W * H, 0.f); FILE *D = fopen(v[4], "wb");
  for (auto &q : p) {
    float *c = &T[((size_t)(int)q.y * W + (int)q.x) * 3]; double t = pow(min(1.f, c[0]), .55), big = c[1] == 0 && R(g) < .02 ? 1.6 : 1;
    double r = 1.25 * (.75 + .3 * R(g) + .3 * t) * big, a = min(1., (.3 + .3 * R(g) + 1.1 * t) * (big > 1 ? 1.4 : 1)); float o[6] = {q.x, q.y, (float)r, (float)a, c[1], c[2]}; fwrite(o, 4, 6, D);
    for (int y = max(0, (int)(q.y - r - 1)); y <= min(H - 1, (int)(q.y + r + 1)); y++) for (int x = max(0, (int)(q.x - r - 1)); x <= min(W - 1, (int)(q.x + r + 1)); x++) {
      float &b = A[(size_t)y * W + x]; b = max<double>(b, clamp(r + .5 - hypot(x + .5 - q.x, y + .5 - q.y), 0., 1.) * a); }
  }
  fclose(D); fprintf(stderr, "%s: %zu puntini\n", v[4], p.size()); printf("P6\n%d %d\n255\n", W, H); const double C[3] = {242, 239, 232}, B[3] = {4, 4, 5};
  vector<unsigned char> o(A.size() * 3); for (size_t i = 0; i < A.size(); i++) for (int k = 0; k < 3; k++) o[i * 3 + k] = B[k] + (C[k] - B[k]) * A[i] + .5;
  fwrite(o.data(), 1, o.size(), stdout);
}
