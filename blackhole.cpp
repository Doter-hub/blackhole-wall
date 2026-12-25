// Buco nero a puntini, disegnato da zero (nessuna immagine di partenza).
// Luce in metrica di Schwarzschild (M=1), disco sottile Page-Thorne, effetto Doppler, poi puntinatura.
//   g++ -O2 -o blackhole blackhole.cpp && ./blackhole 2560 1600 [puntini.bin] > sfondo.ppm
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
#include <algorithm>
using namespace std;
const double PI = M_PI, INC = 81 * PI / 180, RIN = 6, ROUT = 46;
const int NB = 3000, NP = 1500; const double BMAX = 75, PMAX = 2.5 * PI + .1;
vector<float> U((size_t)NB * NP, 0.f);          // u=1/r lungo il raggio; 0 = fuggito o caduto

void table() {
  const int SUB = 4; double h = PMAX / NP / SUB;
  for (int i = 0; i < NB; i++) {
    double b = (i + .5) * BMAX / NB, u = 0, v = 1 / b;
    auto a = [](double u) { return 3 * u * u - u; };
    for (int j = 0; j < NP; j++) {
      U[(size_t)i * NP + j] = u;
      for (int s = 0; s < SUB; s++) {
        double k1 = v, l1 = a(u), k2 = v + h/2*l1, l2 = a(u + h/2*k1), k3 = v + h/2*l2, l3 = a(u + h/2*k2),
               k4 = v + h*l3, l4 = a(u + h*k3);
        u += h/6*(k1 + 2*k2 + 2*k3 + k4); v += h/6*(l1 + 2*l2 + 2*l3 + l4);
      }
      if (u <= 0 || u >= .5) break;
    }
  }
}
double uat(double b, double p) {
  double x = b * NB / BMAX - .5, y = p * NP / PMAX; int i = (int)floor(x), j = (int)y;
  if (i < 0 || i + 1 >= NB || j + 1 >= NP) return 0;
  double fx = x - i, fy = y - j; const float *A = &U[(size_t)i * NP + j], *B = A + NP;
  if (A[0] <= 0 || A[1] <= 0 || B[0] <= 0 || B[1] <= 0) return 0;
  return (A[0]*(1-fy) + A[1]*fy)*(1-fx) + (B[0]*(1-fy) + B[1]*fy)*fx;
}
double flux(double r) {
  double s = sqrt(r), s3 = sqrt(3.), s6 = sqrt(6.);
  return pow(r, -2.5) / (1 - 3 / r) * (s - s6 + s3/2 * log((s + s3)*(s6 - s3) / ((s - s3)*(s6 + s3))));
}
double smooth(double a, double b, double x) { x = clamp((x - a)/(b - a), 0., 1.); return x*x*(3 - 2*x); }

double gR, gF;                                   // raggio e angolo sul disco dell'ultimo punto calcolato
double disk(double X, double Y, bool &hole) {    // luminosita' vista nel punto (X,Y), in unita' di M
  double b = hypot(X, Y), th = atan2(Y, X), p0 = atan2(cos(INC), -sin(th) * sin(INC)), I = 0;
  bool hit = false; gR = 0;
  for (int k = 0; k < (Y > -2 ? 2 : 1); k++) {      // sotto il disco niente immagine secondaria: si confonde
    double u = uat(b, p0 + k * PI); if (u <= 0) continue;
    double r = 1 / u; if (r < RIN || r > ROUT) continue;
    double z = (1 + pow(r, -1.5) * X * sin(INC)) / sqrt(1 - 3 / r);
    I += flux(r) / pow(z, 4) * (1 - smooth(ROUT * .12, ROUT, r)) * (k ? 1.6 : 1); hit = true;
    if (k == 0) { gR = r; gF = atan2(-cos(th) * sin(p0), sin(INC) * cos(p0) - sin(th) * cos(INC) * sin(p0)); }
    if (k == 0) break;                           // il disco davanti copre quello dietro
  }
  hole = !hit && b < 13 && Y > -4;
  return I;
}

int main(int c, char **v) {
  int W = c > 1 ? atoi(v[1]) : 2560, H = c > 2 ? atoi(v[2]) : 1600; double S = W / 2560.;
  table();
  double ppm = 40 * S, cx = W * .54, cy = H * .53, mx = 0;
  vector<float> T((size_t)W * H); vector<char> hole((size_t)W * H);
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
    bool h; double t = disk((x + .5 - cx)/ppm, (cy - y - .5)/ppm, h);
    T[(size_t)y*W + x] = t; hole[(size_t)y*W + x] = h; mx = max(mx, t);
  }
  mt19937_64 g(7); uniform_real_distribution<double> R(0, 1);
  const double RD = 1.25 * S, CELL = 1.3 * S; int GW = W / CELL + 2, GH = H / CELL + 2;
  struct P { float x, y; }; vector<P> pts; vector<int> grid((size_t)GW * GH, -1);
  for (long n = 0; n < 30000000L; n++) {
    double x = R(g) * W, y = R(g) * H; size_t q = (size_t)(int)y * W + (int)x;
    if (hole[q]) continue;
    double t = 1.25 * pow(T[q] / mx, .86), rr = hypot(x - cx, y - cy) / W;
    t = max(t, .0085 * (1 - .75 * smooth(.25, .65, rr)));       // polvere di fondo
    double d = clamp(2.15 / sqrt(t), 1.9, 48.) * S * (.8 + .4 * R(g));
    int gx = x / CELL, gy = y / CELL, k = d / CELL + 1; bool ok = true;
    for (int j = max(0, gy - k); ok && j <= min(GH - 1, gy + k); j++)
      for (int i = max(0, gx - k); i <= min(GW - 1, gx + k); i++) {
        int e = grid[(size_t)j * GW + i];
        if (e >= 0 && hypot(pts[e].x - x, pts[e].y - y) < d) { ok = false; break; }
      }
    if (ok && grid[(size_t)gy * GW + gx] < 0) { grid[(size_t)gy * GW + gx] = pts.size(); pts.push_back({(float)x, (float)y}); }
  }
  vector<float> A((size_t)W * H, 0.f);
  FILE *D = c > 3 ? fopen(v[3], "wb") : 0;       // elenco dei puntini per l'animazione: x y raggio opacita' R angolo
  for (auto &p : pts) {
    double t = pow(T[(size_t)(int)p.y * W + (int)p.x] / mx, .5), big = R(g) < .012 ? 1.5 : 1;
    double r = RD * (.75 + .3 * R(g) + .3 * t) * big, a = min(1., .3 + .3 * R(g) + 1.2 * t) * (big > 1 ? 1.3 : 1);
    if (D) { bool h; disk((p.x - cx)/ppm, (cy - p.y)/ppm, h); float q[6] = {p.x, p.y, (float)r, (float)min(1., a), (float)gR, (float)gF}; fwrite(q, 4, 6, D); }
    for (int y = max(0, (int)(p.y - r - 1)); y <= min(H - 1, (int)(p.y + r + 1)); y++)
      for (int x = max(0, (int)(p.x - r - 1)); x <= min(W - 1, (int)(p.x + r + 1)); x++) {
        double k = clamp(r + .5 - hypot(x + .5 - p.x, y + .5 - p.y), 0., 1.) * a;
        float &o = A[(size_t)y * W + x]; o = max<double>(o, min(k, 1.));
      }
  }
  if (D) fclose(D);
  fprintf(stderr, "puntini: %zu\n", pts.size());
  printf("P6\n%d %d\n255\n", W, H); const double C[3] = {242, 239, 232}, B[3] = {4, 4, 5};
  vector<unsigned char> o((size_t)W * H * 3);
  for (size_t i = 0; i < A.size(); i++) for (int k = 0; k < 3; k++) o[i*3 + k] = B[k] + (C[k] - B[k]) * A[i] + .5;
  fwrite(o.data(), 1, o.size(), stdout);
}
