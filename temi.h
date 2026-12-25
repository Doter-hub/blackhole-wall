// Le scene dei temi nuovi (incluso da blackhole-term.cpp). Tutto si ripete esattamente ogni LOOP secondi.
//   buco nero 3 spaziotempo | morte nera 4 stazione, 5 superlaser, 6 puntamento, 7 piani segreti
//   luna 8 fase, 9 tra le mani, 10 maree, 11 eclissi | vortice 12 vortice, 13 correnti, 14 giroscopio, 15 tornado
#include <complex>
static const char *NOMI[16] = {"SINGOLARITÀ", "SISTEMA BINARIO", "ORIZZONTE DEGLI EVENTI", "SPAZIOTEMPO", "STAZIONE DA BATTAGLIA", "SUPERLASER", "COMPUTER DI PUNTAMENTO", "PIANI SEGRETI",
  "FASE LUNARE", "TRA LE MANI", "MAREE", "ECLISSI", "VORTICE", "CORRENTI", "GIROSCOPIO", "TORNADO"};
static double fr(double x) { return x - floor(x); }
static double hs(double i) { return fr(sin(i * 12.9898 + 4.1) * 43758.5453); }
static double sm(double a, double b, double x) { x = clamp01((x - a) / (b - a)); return x * x * (3 - 2 * x); }

// ---- luna di oggi: eta' in giorni e nome della fase
static const double SINODICO = 29.530588853;
static double eta() { return SINODICO * fr((time(0) - 947182440.) / 86400 / SINODICO); }
static const char *fase() { static const char *N[8] = {"luna nuova", "luna crescente", "primo quarto", "gibbosa crescente", "luna piena", "gibbosa calante", "ultimo quarto", "luna calante"}; return N[(int)floor(eta() / SINODICO * 8 + .5) % 8]; }

// ---- oggetti
struct Pt { double x, y, z, h; };
static const vector<Pt> &sfera() {                       // punti sparsi in modo uniforme su una sfera
  static vector<Pt> S; if (S.empty()) { mt19937 g(3); auto U = [&] { return (g() % 100000) / 1e5; }; const int N = 26000;
    for (int i = 0; i < N; i++) { double y = 1 - 2 * (i + U()) / N, a = i * 2.399963 + .012 * U(), r = sqrt(1 - y * y); S.push_back({r * cos(a), y, r * sin(a), U()}); } }
  return S;
}
template <class F> static void stazione(double t, double cx, double cy, double R, double carica, F out) {
  double sw = .16 * sin(2 * M_PI * t / LOOP), dx = -.33, dy = .40, dz = sqrt(1 - dx * dx - dy * dy), D0 = dx * cos(sw) + dz * sin(sw), D2 = dz * cos(sw) - dx * sin(sw), dens = min(1., R * R / 9000);
  for (auto &p : sfera()) {
    double x = p.x * cos(sw) + p.z * sin(sw), z = p.z * cos(sw) - p.x * sin(sw), y = p.y; if (z < 0) continue;
    double c = acos(min(1., x * D0 + y * dy + z * D2)), l = max(0., .3 * x + .62 * y + .72 * z), v = .17 + 1.35 * pow(l, 1.6) * (1 - .7 * sm(.05, -.75, x)) + (y < 0 ? .16 * max(0., x + .7) : 0), lon = atan2(p.x, p.z), lat = asin(y);
    v *= .55 + .6 * hs(floor(lon * 7) + 31 * floor(lat * 8)); if (fr(lat * 8) < .08) v *= .4;
    double lim = .98 - .75 * pow(fabs(y - .05), 1.2) + .3 * (hs(floor(y * 30) + 7) - .5); if (x > lim) v *= fr(y * 15) < .28 ? .7 : 0;
    if (fabs(y + .03) < .018) v = 0; else if (fabs(y + .03) < .045) v = v * 1.4 + .05;
    if (y < -.12 && hs(floor(lon * 5 + 2 * y) + 17 * floor(lat * 9)) < .30) v *= .3;
    if (c < .31) v = c < .035 ? 1 : .05 + (c > .27 ? .5 * sm(.1, -.3, x - D0) : 0) + carica * .7 * (1 - c / .31); if (fabs(c - .31) < .02) v = .3 + .5 * l;
    if (p.h < v * dens * 1.5) out(cx + x * R, cy - y * R, .85, min(1., .45 + .6 * v), c < .31 && carica > .2);
  }
  for (int k = 0; k < 150; k++) { double a = 2 * M_PI * k / 150; if (cos(a) < .5 || fabs(sin(a)) < .05) out(cx + R * cos(a), cy - R * sin(a), .6, .22 + .2 * max(0., sin(a)), 0); }
}
template <class F> static void lunaGlobo(double cx, double cy, double R, double ph, double luce, F out) {   // ph: 0 nuova, pi piena
  double sx = sin(ph), sz = -cos(ph), dens = min(1., R * R / 13000);
  static const double M[7][5] = {{-.45, .30, .34, .30, .8}, {.10, .42, .22, .18, .7}, {.38, .18, .24, .22, .8}, {-.62, -.05, .24, .34, .7}, {.62, .30, .13, .13, .7}, {-.28, -.36, .22, .18, .5}, {.55, -.10, .16, .20, .55}};
  for (auto &p : sfera()) if (p.z > 0) {
    double sea = 0; for (auto &m : M) sea = max(sea, m[4] * sm(1.2, .6, hypot((p.x - m[0]) / m[2], (p.y - m[1]) / m[3]) + .25 * sin(p.x * 21 + m[0] * 9) * sin(p.y * 17)));
    double cr = 1; for (int k = 0; k < 26; k++) { double a = 6.28 * hs(k), r = .95 * sqrt(hs(k + 50)), q = hypot(p.x - r * cos(a), p.y - r * sin(a)) / (.03 + .06 * hs(k + 90)); if (q < 1.4) cr *= q < .8 ? .45 : 1.35; }
    double ty = hypot(p.x + .12, p.y + .72), l = p.x * sx + p.z * sz, v = (l > 0 ? pow(l, .45) : 0) * (1 - .78 * sea) * cr * (ty < .07 ? 1.5 : 1) + .035; v *= luce;
    if (p.h < v * dens * 1.15) out(cx + p.x * R, cy - p.y * R, .85, min(1., .35 + .7 * v), 0);
  }
  for (int k = 0; k < 170; k++) { double a = 2 * M_PI * k / 170; out(cx + R * cos(a), cy - R * sin(a), .6, cos(a) * sx > .05 || sz > .8 ? .8 * luce : .2, 0); }
}
template <class F> static void vorticeAnello(double t, double cx, double cy, double rx, double rate, int n, double len, F out) {   // trattini in orbita; larghezza rx in pixel
  double c = cos(-.21 * (rate < .3 ? .55 : 1)), s = sin(-.21 * (rate < .3 ? .55 : 1));
  for (int i = 0; i < n; i++) {
    double r = rx * (.56 + .44 * (.5 * hs(i) + .5 * hs(i + 900))), a0 = 6.2832 * hs(i + 300), off = (hs(i + 500) - .5) * rx * .05, lu = .5 + .5 * hs(i + 700); int m = 5 + i % 4;
    for (int k = 0; k < m; k++) for (double q = 0; q < len; q += 1.7) {
      double a = a0 + 2 * M_PI * (k + t / LOOP) / m - q / r, x = cos(a) * r, y = sin(a) * r * rate + off; out(cx + c * x - s * y, cy + s * x + c * y, .7, lu * (.12 + .88 * pow(.5 + .5 * sin(a + .55), 1.5)), i % 11 == 0); }
  }
}
struct Mano { float x, y, v; bool luna; };                // lo sfondo rimpicciolito: ogni cella raccoglie la luce dei suoi puntini
static const vector<Mano> &mani() {
  static vector<Mano> M; static bool letto = false; if (letto) return M; letto = true; const char *h = getenv("HOME");
  FILE *f = fopen((string(h ? h : "") + "/.local/share/blackhole/luna.bin").c_str(), "rb"); if (!f) return M;
  const int C = 9, GW = 2560 / C + 1, GH = 1600 / C + 1; vector<float> v(GW * GH), m(GW * GH); float d[6];
  while (fread(d, 4, 6, f) == 6) { int q = (int)d[1] / C * GW + (int)d[0] / C; if (q >= 0 && q < GW * GH) { v[q] += d[3] * d[2]; if (d[4] == 1) m[q]++; } } fclose(f);
  for (int q = 0; q < GW * GH; q++) if (v[q] > 0) { double l = min(1., v[q] / 13.); if (l < .1 && hs(q) > .5) continue; M.push_back({float((q % GW + .5 + .5 * (q / GW % 2)) * C), float((q / GW + .5) * C), (float)l, m[q] > 0}); }
  return M;
}

// ---- impaginazione
static string quanto(const char *k) { string a = get(k), b = get(k, 1); size_t i = a.find(' '), j = b.find(' '); if (i != string::npos && j != string::npos && a.substr(i) == b.substr(j)) a.resize(i); return a + " / " + b; }   // "9.4 / 30.8 GiB"
static Scene layoutTema(int sid) {
  Scene S; S.cols = WIDE; string song = get("song").empty() ? "" : "♪ " + get("song"), mem = quanto("mem"), dsk = quanto("disk"), tit = spaced(NOMI[sid]);
  double pm = pct("mem", 2), pd = pct("disk", 2), pb = pct("bat", 0); bool B = !get("bat").empty(); string bat = get("bat", 1);
  bat = bat.find("Discharging") != string::npos ? "a batteria" : bat.find("Charging") != string::npos ? "in carica" : "alla corrente";
  auto col = [&](int r, int c, const char *k, const string &v, double p) { add(r, c, k, 0); add(r + 1, c, v, 2, 27); if (p >= 0) add(r + 2, c, bar(p, 16) + " " + perc(p), 1); };
  auto tre = [&](int r) { col(r, 0, "memoria", mem, pm); col(r, 35, "disco", dsk, pd); if (B) col(r, 70, "energia", bat, pb); else col(r, 70, "acceso da", up(), -1); };
  auto riga = [&](int r, int c, const char *k, const string &v, int w = 40) { add(r, c, k, 0); add(r, c + 12, v, 1, w); };
  auto mis = [&](int r, int c, const char *k, const string &v, double p) { add(r, c, k, 0); add(r, c + 12, bar(p, 14), 1); add(r, c + 28, perc(p), 2); add(r, c + 34, v, 0, 95 - c - 34); };
  auto lato = [&](int r, bool sx, const string &v, const string &k) { if (sx) addR(r, 23, v, 2, 23), addR(r + 1, 23, k, 0, 23); else add(r, 73, v, 2, 23), add(r + 1, 73, k, 0, 23); };
  string cpu = sub(sub(sub(get("cpu"), "Intel(R) "), "(TM)"), "AMD "), gpu = sub(get("gpu"), " Laptop GPU"), wm = sub(get("wm"), " (Wayland)");
  switch (sid) {
  case 3: case 5: case 10:
    S.rows = 17; add(0, 0, tit, 2); addR(0, 96, get("os") + "  ·  " + get("kernel"), 0, 50); tre(13); addR(1, 96, song, 0, 50);
    if (sid == 10) { add(1, 0, string(fase()) + "  ·  acceso da " + up(), 0); } S.reg = {{2, 0, 10, 96, true}}; break;
  case 4:
    S.rows = 16; add(1, 41, tit, 2); add(2, 41, get("os") + " " + get("os", 1) + "  ·  operativa da " + up(), 0, 54);
    mis(4, 41, "memoria", mem, pm); mis(5, 41, "disco", dsk, pd); if (B) mis(6, 41, "energia", bat, pb);
    riga(8, 41, "kernel", get("kernel")); riga(9, 41, "shell", get("shell")); riga(10, 41, "scrivania", wm); riga(11, 41, "processore", cpu); riga(12, 41, "grafica", gpu); add(14, 41, song, 0, 54); S.reg = {{0, 0, 16, 38, true}}; break;
  case 6:
    S.rows = 16; addC(0, 48, tit, 2); lato(3, true, cpu, load[0] < 0 ? "processore" : "processore al " + num(load[0], "%")); lato(7, true, gpu, load[1] < 0 ? "grafica a riposo" : "grafica al " + num(load[1], "%")); lato(11, true, up(), "in volo da");
    lato(3, false, mem, "memoria " + bar(pm, 9) + " " + perc(pm)); lato(7, false, dsk, "disco " + bar(pd, 9) + " " + perc(pd)); if (B) lato(11, false, perc(pb) + " " + bat, "energia " + bar(pb, 9)); else lato(11, false, get("kernel"), "kernel");
    addC(15, 48, song.empty() ? get("os") : song, 0, 60); S.reg = {{1, 25, 14, 46, true}}; break;
  case 7:
    S.rows = 16; add(0, 50, tit, 2); { auto v = [&](int r, const string &k, const string &x, const string &d) { add(r, 50, x, 2, 26); addR(r, 95, d, 1, 24); add(r + 1, 50, k, 0, 45); };
      v(2, "piatto del laser · sistema", get("os") + " " + get("os", 1), get("kernel")); v(5, "nucleo del reattore · memoria", mem, bar(pm, 10) + " " + perc(pm)); v(8, "trincea equatoriale · disco", dsk, bar(pd, 10) + " " + perc(pd));
      if (B) v(11, "generatori · energia", bat, bar(pb, 10) + " " + perc(pb)); else v(11, "ponte di comando · shell", get("shell"), ""); } add(14, 50, "acceso da " + up() + (song.empty() ? "" : "  ·  " + song), 0, 45); S.reg = {{0, 0, 16, 49, true}}; break;
  case 8: {
    double e = eta(), il = (1 - cos(2 * M_PI * e / SINODICO)) / 2, piena = fmod(SINODICO * 1.5 - e, SINODICO);
    S.rows = 16; addC(0, 48, tit, 2); lato(3, true, fase(), "stanotte"); lato(7, true, perc(il), "illuminata"); lato(11, true, "giorno " + to_string((int)e + 1), "su 29"); lato(3, false, get("os"), get("kernel")); lato(7, false, mem, "memoria " + bar(pm, 9) + " " + perc(pm)); lato(11, false, dsk, "disco " + bar(pd, 9) + " " + perc(pd));
    addC(15, 48, piena < .5 || piena > SINODICO - .5 ? "stanotte è piena" : "luna piena tra " + to_string((int)lround(piena)) + (lround(piena) == 1 ? " giorno" : " giorni"), 0); S.reg = {{1, 25, 14, 46, true}}; } break;
  case 9:
    S.rows = 17; add(1, 47, tit, 2); add(2, 47, get("os") + "  ·  " + get("kernel"), 0, 48); { auto g = [&](int r, const char *k, const string &v, double p) { add(r, 47, v, 2, 30); addR(r, 95, k, 0); add(r + 1, 47, bar(p, 43) + " " + perc(p), 1); };
      g(4, "memoria", mem, pm); g(7, "disco", dsk, pd); if (B) g(10, "energia", bat, pb); } add(13, 47, get("shell"), 1, 20); addR(13, 95, "acceso da " + up(), 0); add(14, 47, song.empty() ? wm : song, 0, 48); S.reg = {{0, 0, 17, 44, true}}; break;
  case 11:
    S.rows = 17; addC(6, 48, tit, 2); addC(8, 48, get("os"), 1, 22); addC(9, 48, get("kernel"), 0, 22); addC(10, 48, "acceso da " + up(), 0, 24);
    lato(4, true, mem, bar(pm, 9) + " " + perc(pm) + " memoria"); lato(4, false, dsk, "disco " + bar(pd, 9) + " " + perc(pd)); lato(11, true, get("shell"), "shell"); if (B) lato(11, false, perc(pb) + " " + bat, "energia " + bar(pb, 9)); else lato(11, false, wm, "scrivania"); S.reg = {{0, 24, 17, 48, true}}; break;
  case 12:
    S.rows = 17; addC(6, 48, tit, 2); addC(8, 48, get("os") + "  ·  " + get("kernel"), 1, 44); addC(9, 48, get("shell") + "  ·  " + wm, 0, 44); addC(10, 48, "acceso da " + up(), 0);
    add(0, 0, "memoria", 0); add(1, 0, mem, 2); add(2, 0, bar(pm, 12) + " " + perc(pm), 1); addR(14, 96, "disco", 0); addR(15, 96, dsk, 2); addR(16, 96, perc(pd) + " " + bar(pd, 12), 1); S.reg = {{0, 0, 17, 96, true}}; break;
  case 13:
    S.rows = 17; addC(4, 48, perc(pm), 2); addC(5, 48, "memoria", 0); addC(6, 48, get("mem"), 1); add(12, 0, tit, 2); addR(12, 96, song.empty() ? wm : song, 0, 60);
    { int c = 0; auto q = [&](const char *k, const string &v, const string &b) { add(14, c, k, 0); add(15, c, v, 2, 22); add(16, c, b, 1, 22); c += 25; }; q("sistema", get("os"), get("kernel")); q("disco", dsk, bar(pd, 12) + " " + perc(pd)); if (B) q("energia", bat, bar(pb, 12) + " " + perc(pb)); q("acceso da", up(), get("shell")); } S.reg = {{0, 0, 11, 96, true}}; break;
  case 14: {
    S.rows = 16; add(1, 45, tit, 2); add(2, 45, get("os") + "  ·  " + get("kernel") + "  ·  da " + up(), 0, 50); auto kv = [&](int r, const char *m, const char *k, const string &v, double p) { add(r, 45, m, 2); add(r, 48, v, 2, 26); addR(r, 92, perc(p), 2); add(r + 1, 48, k, 0); add(r + 1, 60, bar(p, 32), 1); };
    kv(4, "◯", "memoria", mem, pm); kv(7, "◎", "disco", dsk, pd); if (B) kv(10, "◉", "energia", bat, pb); add(13, 48, song.empty() ? get("shell") + "  ·  " + wm : song, 0, 44); S.reg = {{0, 0, 16, 42, true}}; } break;
  default: {
    S.rows = 17; add(0, 0, tit, 2); int r = 2; auto g = [&](const string &k, const string &v, int st = 1) { if (v.empty()) return; double h = 1 - r / 16.; int e = 76 - (int)lround((26 + 620 * pow(h, 1.7)) / 620 * 17) - 6; addR(r, e, v, st, 46); addR(r, e - len(wide(v)) - 2, k, 0); r++; };
    g("sistema", get("os"), 2); g("kernel", get("kernel")); g("shell", get("shell")); g("scrivania", wm); g("processore", cpu); g("grafica", gpu); r++; g("memoria", mem + "  " + bar(pm, 10) + " " + perc(pm)); g("disco", dsk + "  " + bar(pd, 10) + " " + perc(pd)); if (B) g("energia", bat + "  " + bar(pb, 10) + " " + perc(pb)); r++; g("acceso da", up(), 2); g("", song, 0); S.reg = {{0, 56, 17, 40, true}}; }
  }
  return S;
}

// ---- disegno
template <class F> static void emitTema(int sid, const Scene &S, double t, F out) {
  double W = S.cols * cw, H = S.rows * ch, u = fr(t / LOOP), tau = 2 * M_PI * u;
  auto cielo = [&](double x0, double y0, double w, double h, int n) { for (int i = 0; i < n; i++) { double f = hs(i + 11), k = 1 + i % 2; out(x0 + hs(i) * w, y0 + hs(i + 400) * h, .55 + .55 * f, (.14 + .55 * f * f) * (.65 + .35 * sin(k * tau + 6.28 * hs(i + 77))), i % 9 == 0); } };
  auto seg = [&](double ax, double ay, double bx, double by, double st, double sz, double l, int c, double off = 0) { double d = hypot(bx - ax, by - ay); for (double q = off * st; q < d; q += st) out(ax + (bx - ax) * q / d, ay + (by - ay) * q / d, sz, l, c); };
  auto cer = [&](double x, double y, double rx, double ry, int n, double sz, double l, int c, double f = 0) { for (int i = 0; i < n; i++) { double a = 2 * M_PI * (i + f) / n; out(x + rx * cos(a), y + ry * sin(a), sz, l, c); } };
  if (S.cols < WIDE) {                                   // finestra stretta: solo il protagonista
    if (S.reg.empty()) return; double w = S.reg[0].cols * cw, R = min(w * .42, H * .42); int k = sid / 4;
    if (k == 0) hole(t, w / 2, H * .56, min(w / 68, H / 40), 0, 0, 1e9, 1e9, out); else if (k == 1) stazione(t, w / 2, H / 2, R, 0, out); else if (k == 2) { cielo(0, 0, w, H, 40); lunaGlobo(w / 2, H / 2, R, 2 * M_PI * eta() / SINODICO, 1, out); } else vorticeAnello(t, w / 2, H / 2, w * .48, .4, 60, 15, out);
    return;
  }
  switch (sid) {
  case 3: {                                              // rete che sprofonda, percorsa da puntini che cadono
    double X = W / 2, Y = 6 * ch, s = W / 26; auto P = [&](double x, double z, double l, double sz, int c) { double r = hypot(x, z), w = 9.5 / (r + 1.05) - 9.5 / 14; double px = X + x * s * (1 + z * .012), py = Y + z * s * .165 + w * ch * .86; if (r > .32 && fabs(px - X) < W / 2 && r < 14.5) out(px, py, sz, l * min(1., .30 + 1.3 / (r * .45 + .4)) * sm(14.5, 10.5, r), c); };
    for (double g = -13; g <= 13; g += 1) for (double q = -13; q < 13; q += fabs(g) < 2 ? .07 : .12) { P(g, q, .62, .72, 0); P(q, g, .62, .72, 0); }
    for (int k = 0; k < 12; k++) { double r = .36 * pow(1.19, k); int n = 26 + 5 * k; for (int i = 0; i < n; i++) { double a = 2 * M_PI * (i + u * (k % 2 ? 2 : -2)) / n; P(r * cos(a), r * sin(a), .7, .75, 0); } }
    for (int i = 0; i < 20; i++) for (double r = .34; r < 2.4; r += .035 + .02 * r) { double a = 2 * M_PI * i / 20; P(r * cos(a), r * sin(a), .55, .6, 0); }
    for (int i = 0; i < 130; i++) for (int k = 0; k < 9; k++) { double v = fr(hs(i) + u - k * .006), r = 13 * pow(1 - v, .6) + .35, a = 6.28 * hs(i + 60) + 5 / (r + .6); P(r * cos(a), r * sin(a), 1.6 * (1 - k / 9.) * sm(0, .1, v), 1.05, 1); }
    cer(X, Y + (9.5 / 1.41 - 9.5 / 14) * .86 * ch, 1.35 * cw, .26 * ch, 40, .95, 1, 1, u); } break;
  case 4: cielo(0, 0, 38 * cw, H, 70); stazione(t, 19 * cw, H / 2, min(17.5 * cw, H * .47), .5 - .5 * cos(tau), out); break;
  case 5: {                                              // carica, raggio, il pianeta esplode e si ricompone
    double y = 7 * ch, R = 4.55 * ch, sx = 82 * cw, dx = sx - .33 * R, dy = y - .40 * R, fx = dx - 3.4 * cw, fy = dy + .15 * ch, px = 14 * cw, py = y + .3 * ch, r = 2.7 * ch, ca = sm(.02, .28, u) * sm(.62, .56, u), be = sm(.28, .34, u), off = sm(.60, .57, u), ex = clamp01((u - .47) / .40);
    cielo(0, 2 * ch, W, 10 * ch, 120); stazione(0, sx, y, R, ca, out);
    for (int k = 0; k < 8; k++) { double a = k * .7854 + .3; seg(dx + .27 * R * cos(a), dy + .27 * R * sin(a), fx, fy, 3, .8, ca, 1, fr(u * 24)); }
    if (be > 0 && off > 0) for (int i = 0; i < 1500; i++) { double q = fr(hs(i) + u * 8), j = hs(i + 5000) - .5; if (q < be) out(fx + (px + r * .85 - fx) * q, fy + (py - fy) * q + j * (4 + 3 * sin(tau * 12)), .95, off * (1 - fabs(j)), fabs(j) > .25); }
    if (ca > 0) for (int i = 0; i < 160; i++) { double a = 6.28 * hs(i), q = pow(hs(i + 90), 2) * 9; out(fx + q * cos(a), fy + q * sin(a), .9, ca * (1.1 - q / 9), 1); }
    double back = u > .9 ? sm(.90, 1, u) : 0;
    for (int i = 0; i < 5200; i++) { double a = 6.28 * hs(i), q = sqrt(hs(i + 9000)), x = q * cos(a), yy = q * sin(a), z = sqrt(max(0., 1 - q * q)), land = sm(-.1, .25, sin((atan2(x, z) + .6) * 3 + 2 * sin(yy * 4)) * cos(yy * 3.7)), l = (.14 + .75 * land) * max(.10, x * -.5 - yy * .5 + z * .7);
      if (ex <= 0) out(px + x * r, py + yy * r, .85, l * (1 + 2.5 * sm(.40, .47, u)), 0);
      else { double v = hs(i + 700) < .3 ? 1 : hs(i + 800), g = 1 - exp(-3.2 * ex), rr = v == 1 ? 3.6 : 2.6 * v; double ax = x + cos(a) * rr * g, ay = yy + sin(a) * rr * g * (v == 1 ? .30 : 1); out(px + ax * r, py + ay * r, .9, .95 * pow(1 - ex, 1.3), v == 1); if (back > 0) out(px + x * r, py + yy * r, .85, l * back, 0); } }
  } break;
  case 6: {                                              // la corsa nella trincea
    double X = W / 2, Y = 6.4 * ch, w = 15.5 * cw, a = 3.6 * ch, b = 6.6 * ch, x0 = 26 * cw, x1 = 70 * cw, y0 = 1.3 * ch, y1 = 14.7 * ch; auto o = [&](double x, double y, double s, double l, int c) { if (x > x0 && x < x1 && y > y0 && y < y1) out(x, y, s, l, c); };
    auto sg = [&](double ax, double ay, double bx, double by, double st, double l, int c) { double d = hypot(bx - ax, by - ay); for (double q = 0; q < d; q += st) o(ax + (bx - ax) * q / d, ay + (by - ay) * q / d, .75, l, c); };
    for (int s = -1; s <= 1; s += 2) { sg(X, Y, X + s * w * 1.5, Y + b * 1.5, 4, .6, 0); sg(X, Y, X + s * w * 1.5, Y - a * 1.5, 4, .8, 0); sg(X, Y, X + s * w * 3, Y - a * 1.5, 7, .3, 0); sg(X, Y, X + s * w * .5, Y + b * 1.5, 7, .25, 0); }
    for (int k = 0; k < 14; k++) { double z = k + 1 - fr(u * 4), s = 1.15 / max(.55, z), l = min(1., .18 + 1.1 / z); if (z < .6) continue; sg(X - w * s, Y - a * s, X - w * s, Y + b * s, 4, l, 0); sg(X + w * s, Y - a * s, X + w * s, Y + b * s, 4, l, 0); sg(X - w * s, Y + b * s, X + w * s, Y + b * s, 4, l, 0);
      sg(X - w * s, Y - a * s, X - w * s * 2.4, Y - a * s, 6, l * .5, 0); sg(X + w * s, Y - a * s, X + w * s * 2.4, Y - a * s, 6, l * .5, 0); }
    double c = sm(0, .7, u) * sm(1, .92, u), g = 8.5 * cw * (1 - .78 * c); for (int s = -1; s <= 1; s += 2) { sg(X + s * g, Y - 2 * ch, X + s * g, Y + 2 * ch, 3, 1, 1); sg(X + s * g, Y - 2 * ch, X + s * (g + cw), Y - 2 * ch, 3, 1, 1); sg(X + s * g, Y + 2 * ch, X + s * (g + cw), Y + 2 * ch, 3, 1, 1); }
    for (int k = 0; k < 24; k++) { double q = 2 * M_PI * k / 24; out(X + 5 * cos(q), Y + 5 * sin(q), .8, .5 + .5 * c, 1); } out(X, Y, 1.6, 1, 1);
    for (int i = 0; i < 4; i++) { double cx = i % 2 ? x1 : x0, cy = i / 2 ? y1 : y0, dx = i % 2 ? -1 : 1, dy = i / 2 ? -1 : 1; seg(cx, cy, cx + dx * 3 * cw, cy, 3, .9, .9, 0); seg(cx, cy, cx, cy + dy * 1.4 * ch, 3, .9, .9, 0); } } break;
  case 7: {                                              // spaccato con il siluro che scende nel pozzo
    double X = 17 * cw, Y = H / 2, R = min(15.5 * cw, H * .455); cer(X, Y, R, R, 260, .85, .95, 0); cer(X, Y, R * .965, R * .965, 160, .6, .35, 0);
    for (double m : {.35, .7}) for (int i = 0; i < 150; i++) { double a = 2 * M_PI * i / 150; out(X + R * m * cos(a), Y + R * sin(a) * .985, .6, .20, 0); }
    for (double l : {-.75, -.5, -.25, .28, .52, .76}) { double w = sqrt(1 - l * l) * R; seg(X - w, Y + l * R, X + w, Y + l * R, 6, .6, .24, 0); }
    seg(X - R, Y - 2.5, X + R, Y - 2.5, 3, .8, .9, 0); seg(X - R, Y + 2.5, X + R, Y + 2.5, 3, .8, .9, 0);
    double dx = X - .42 * R, dy = Y - .46 * R; for (double k : {.23, .16, .05}) cer(dx, dy, k * R, k * R, (int)(k * 260) + 6, .8, .85, 0, u);
    double hit = sm(.72, .78, u) * sm(1, .80, u), Rn = R * .15; for (int k = 0; k < 4; k++) cer(X, Y + .30 * R, Rn * (1 - .25 * k), Rn * (1 - .25 * k), 44 - 9 * k, .85, .75 + .25 * sin(tau * 2 - k), 1, k % 2 ? u * 4 : -u * 4);
    if (hit > 0) for (int k = 0; k < 3; k++) { double q = Rn * (1 + 3.5 * fr((u - .72) * 3 + k / 3.)); cer(X, Y + .30 * R, q, q, 70, .8, hit * (1.2 - q / Rn / 4.5), 1); }
    double px = X + .30 * R, py = Y - .955 * R; seg(px, py, px, Y - .25 * R, 4, .65, .55, 0); seg(px + 5, py, px + 5, Y - .25 * R, 4, .65, .55, 0); seg(px, Y - .25 * R, X + 2, Y + .14 * R, 4, .65, .55, 0); seg(px + 5, Y - .25 * R, X + 7, Y + .16 * R, 4, .65, .55, 0);
    double v = clamp01(u / .72); if (u < .72) for (int k = 0; k < 16; k++) { double q = max(0., v - k * .011), L1 = .705 * R, L2 = hypot(px - X, .40 * R), d = q * (L1 + L2), f = d < L1 ? 0 : (d - L1) / L2; out(px + 2.5 + (X + 4 - px) * f, d < L1 ? py + d : Y - .25 * R + .40 * R * f, 1.5 - k * .05, 1 - k / 17., 1); }
    auto guida = [&](double x, double y, double r) { double yy = (r + .5) * ch, k = 38 * cw; seg(x, y, k, yy, 6, .7, .5, 0, 1 - fr(u * 4)); seg(k, yy, 48.6 * cw, yy, 6, .7, .5, 0, 1 - fr(u * 4)); out(x, y, 2, 1, 1); }; guida(dx + .16 * R, dy - .16 * R, 2); guida(X + Rn, Y + .30 * R, 5); guida(X + .93 * R, Y, 8); guida(X + .5 * R, Y + .76 * R, 11); } break;
  case 8: { cielo(25 * cw, ch, 46 * cw, 14 * ch, 90); double R = 5.9 * ch, X = W / 2, Y = 8 * ch, e = eta() / SINODICO; lunaGlobo(X, Y, R, 2 * M_PI * e, 1, out);
    double q = R * 1.12; for (int i = 0; i < 59; i++) { double a = 2 * M_PI * i / 59 - M_PI / 2; bool on = i / 59. <= e; out(X + q * cos(a), Y + q * sin(a), on ? 1.2 : .7, on ? .7 + .3 * cos(a - tau) : .3, on); }   // il mese lunare: ogni tacca e' mezza giornata
    double a = 2 * M_PI * e - M_PI / 2; cer(X + q * cos(a), Y + q * sin(a), 5, 5, 16, .9, 1, 1); } break;
  case 9: { double s = min(44 * cw / 1560, H / 1420), x0 = 22 * cw - 1250 * s, y0 = H / 2 - 740 * s, mx = x0 + 1052 * s, my = y0 + 769 * s; int i;
    for (auto &m : mani()) { double x = x0 + m.x * s, y = y0 + m.y * s; if (x < 0 || x > 44 * cw || y < 0 || y > H) continue; double l = pow(m.v, 1.25) * .95 + .08; if (m.luna) l *= .78 + .30 * cos(tau - hypot(x - mx, y - my) / (295 * s) * 3); out(x, y, .42 + .62 * m.v, l, 0); }
    for (i = 0; i < 90; i++) { double v = fr(hs(i) + u), a = 6.28 * hs(i + 40), r = 300 * s * (1 + .9 * v); out(mx + r * cos(a) + 8 * sin(tau + i), my + r * sin(a) - v * 2.2 * ch, .9, sm(0, .15, v) * sm(1, .5, v), i % 3 == 0); } } break;
  case 10: { double mx = 74 * cw, my = 4.9 * ch, R = 2.55 * ch; cielo(0, 2 * ch, W, 5 * ch, 110); lunaGlobo(mx, my, R, M_PI * .93, 1.1, out); double lv[3] = {pct("mem", 2), pct("disk", 2), get("bat").empty() ? .5 : pct("bat", 0)};
    for (int k = 0; k < 12; k++) for (double x = 0; x < W; x += 3.1) { double z = k / 11., y = 7.9 * ch + 3.9 * ch * pow(z, 1.25), A = (2 + 9 * z), f = 2 * M_PI * x / W; double b = -1.5 * ch * exp(-pow((x - mx) / (W * .16), 2)) * (1 - z) * .6;   // la marea si alza sotto la luna
        double w = A * (sin(f * (13 - k * .7 - fr(13 - k * .7)) + (k % 2 ? tau : 2 * tau) + k * 1.7) * .6 + sin(f * (5 + k % 3) - tau + k) * .5), rf = exp(-pow((x - mx + 9 * sin(k * 2.1 + tau)) / (18 + 70 * z), 2)); double q = lv[min(2, (int)(x / W * 3))];
        out(x + (k % 2) * 1.5, y + b + w, .7 + .3 * z, .24 + .55 * z * (.5 + q) * (.6 + .4 * sin(f * 9 + 2 * tau + k)) + rf * (.6 + .4 * sin(2 * tau + k * 2.4 + x * .3)), rf < .05 && w < -A * .6); } } break;
  case 11: { double X = W / 2, Y = H / 2, R = 5.6 * ch; for (int i = 0; i < 620; i++) { double a = 2 * M_PI * i / 620, L = .22 + .42 * pow(.5 + .5 * sin(a * 3 + 1) * sin(a * 5 + .4), 2) + .10 * sin(a * 17) + .5 * pow(fabs(cos(a - .25)), 6); L *= 1 + .10 * sin(tau + a * 4);
      for (int k = 0; k < 26; k++) { double q = pow(hs(i * 31 + k), 1.7), r = R * (1.015 + L * q), sh = .75 + .25 * sin(2 * tau - q * 9 + 6.28 * hs(i)); double x = X + r * cos(a + .05 * q * sin(a * 6)), y = Y + r * sin(a + .05 * q * sin(a * 6)); if (fabs(x - X) < 24 * cw) out(x, y, .75, pow(1 - q, 1.5) * sh, i % 13 == 0); } }
    cer(X, Y, R, R, 330, .9, .95, 0); double a = tau - 1; for (int i = 0; i < 420; i++) { double q = pow(hs(i + 3), 2.4) * 26, b = 6.28 * hs(i + 800); out(X + R * cos(a) + q * cos(b), Y + R * sin(a) + q * sin(b), 1, 1.15 - q / 26, q > 13); }
    for (int i = 0; i < 90; i++) { double b = a + (i - 45) * .012; out(X + R * cos(b), Y + R * sin(b), 1.7 * (1 - fabs(i - 45) / 45.) + .6, 1, 0); } } break;
  case 12: vorticeAnello(t, W / 2, H / 2, W * .495, .25 , 125, 21, [&](double x, double y, double s, double l, int c) { bool txt = (x < 22 * cw && y < 3.2 * ch) || (x > 74 * cw && y > 13.8 * ch) || (fabs(x - W / 2) < 17 * cw && y > 5.8 * ch && y < 11.2 * ch); if (!txt && y > 1 && y < H - 1) out(x, y, s, l, c); }); break;
  case 13: { double X = W / 2, Y = 5.5 * ch, a = 3.25 * ch, L = 170; typedef complex<double> C;   // corrente attorno a un cilindro
    for (int j = 0; j < 46; j++) { double psi = ((j + .5) / 46 - .5) * 10.6 * ch, sp = 1 + j % 2; int n = W / L + 4; for (int i = -2; i < n; i++) { double p0 = (i + hs(j) + u * sp) * L, l = 18 + 46 * hs(j * 7 + 3); for (double q = 0; q < l; q += 1.8) {
          C w((p0 - q) - W / 2, psi), d = sqrt(w * w - 4 * a * a), z = (w + d) / 2.; if (abs(z) < a) z = (w - d) / 2.; double x = X + z.real(), y = Y + z.imag(); if (x < 0 || x > W || y < 0 || y > 11 * ch) continue;
          double v = abs(1. - a * a / (z * z)); out(x, y, .75, (1 - .8 * q / l) * min(1., .16 + .42 * v * v), j % 7 == 3); } } }
    cer(X, Y, a - 5, a - 5, 110, .8, .8, 1, u * 4); double p = pct("mem", 2); for (int i = 0; i < 150 * p; i++) { double b = 2 * M_PI * i / 150 - M_PI / 2; out(X + (a - 10) * cos(b), Y + (a - 10) * sin(b), 1.2, .95, 0); } } break;
  case 14: { double X = 21 * cw, Y = H / 2, R0 = min(20 * cw, H * .47), v[3] = {pct("mem", 2), pct("disk", 2), pct("bat", 0)}; cielo(0, 0, 42 * cw, H, 50);
    for (int i = 0; i < 3; i++) { double R = R0 * (1 - .24 * i), w1 = .9 + i * 1.1 + (i == 1 ? -tau : tau), w2 = .5 + i * .9 + (i == 2 ? tau : 0); for (int k = 0; k < 330; k++) for (int b = -2; b <= 2; b++) { double f = k / 330., a = 2 * M_PI * f, x = cos(a), y = sin(a), z = b * .022; bool on = f < v[i]; if (!on && (b || k % 2)) continue;
          double y1 = y * cos(w1) - z * sin(w1), z1 = y * sin(w1) + z * cos(w1), x1 = x * cos(w2) - z1 * sin(w2), z2 = x * sin(w2) + z1 * cos(w2), pr = 1 / (1 - .28 * z2); out(X + x1 * R * pr, Y + y1 * R * pr, on ? .85 + .25 * z2 : .6, on ? .5 + .45 * z2 : .22, i == 1); } }
    for (int k = 0; k < 500; k++) { double a = 6.28 * hs(k) + tau, r = sqrt(hs(k + 60)) * R0 * .20 * (1 + .12 * sin(2 * tau)); out(X + r * cos(a), Y + r * sin(a), .85, 1 - r / R0 * 3, k % 4 == 0); } } break;
  default: { double X = 76 * cw; for (int i = 0; i < 1050; i++) { double h = pow(hs(i), .85), r = (26 + 620 * pow(h, 1.7)) / 620 * 17 * cw * (.8 + .35 * hs(i + 70)), a0 = 6.2832 * hs(i + 30); int k = 1 + (int)((1 - h) * 3.2); double l = 12 + 16 * hs(i + 9), lu = .5 + .5 * hs(i + 5);
      for (double q = 0; q < l; q += 1.8) { double a = a0 + k * tau - q / (r + 14), x = X + cos(a) * r + (1 - .5 * h) * 1.7 * cw * sin(tau + h * 2.6), y = H - 7 - h * (H - 2.4 * ch) + sin(a) * r * .15; if (x < 95.8 * cw && x > 56 * cw && y > 1) out(x, y, .75, lu * (1 - .6 * q / l) * (.22 + .78 * (.5 + .5 * sin(a))), i % 12 == 0); } }
    for (int i = 0; i < 240; i++) { double a = 6.28 * hs(i + 2) + tau, r = 2 * cw + 11 * cw * hs(i + 40); out(X + r * cos(a), H - 6 - 3 * hs(i + 9) + sin(a) * r * .07, .8, .6 * (1 - r / (14 * cw)), 0); } }
  }
}
