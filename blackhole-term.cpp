// Il "fastfetch" a tema (kitty): scene a puntini, quattro per ogni sfondo, con le informazioni del sistema.
//   blackhole-term            scena con animazione (un tasto qualsiasi la salta)
//   blackhole-term --plain    solo testo
// BH_THEME=0..3 (buco nero, morte nera, luna, vortice), BH_SCENE=0..3: vedi NOMI in temi.h.  BH_INFO: dati gia' letti da fastfetch.
#include <ft2build.h>
#include FT_FREETYPE_H
#include <fontconfig/fontconfig.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#include <algorithm>
#include <chrono>
#include <clocale>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <functional>
#include <random>
#include <string>
#include <vector>
using namespace std;

const char *FONT = "CaskaydiaCove Nerd Font Mono";
const double ROUT = 33, LOOP = 4;  // LOOP: secondi di un ciclo, costruito per ripetersi senza salti
const int FPS = 20, REPEAT = 15, WIDE = 96;   // 15 cicli (circa 1 minuto), poi ferma; WIDE: colonne delle scene grandi
const double FLY0 = .45, FLY = .75, ROWGAP = .04, FADE = .16;

static volatile sig_atomic_t stop_ = 0, winch = 0;
static double clamp01(double x) { return min(1., max(0., x)); }
static double ease(double x) { x = clamp01(x); return x * x * x * (x * (6 * x - 15) + 10); }
static string b64(const string &s) {
  static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; string o;
  for (size_t i = 0; i < s.size(); i += 3) {
    uint32_t v = (uint8_t)s[i] << 16 | (i+1 < s.size() ? (uint8_t)s[i+1] << 8 : 0) | (i+2 < s.size() ? (uint8_t)s[i+2] : 0);
    o += T[v >> 18]; o += T[v >> 12 & 63]; o += i+1 < s.size() ? T[v >> 6 & 63] : '='; o += i+2 < s.size() ? T[v & 63] : '=';
  }
  return o;
}
static void out(const string &s) {
  size_t i = 0;
  while (i < s.size()) { ssize_t n = write(1, s.data() + i, s.size() - i); if (n > 0) i += n; else if (errno != EINTR) return; }
}

// ---- immagine: opacita' e tinta (0 bianco perla, 1 lilla, 2 gomma)
struct Img {
  int w, h; vector<uint8_t> a, c;
  Img(int w, int h) : w(w), h(h), a((size_t)w * h), c((size_t)w * h) {}
  void dot(double x, double y, double r, double k, int tint = 0) {
    if (k <= 0) return;
    for (int j = max(0, (int)floor(y - r - 1)); j <= min(h - 1, (int)(y + r + 1)); j++)
      for (int i = max(0, (int)floor(x - r - 1)); i <= min(w - 1, (int)(x + r + 1)); i++) {
        double v = 255 * min(k, 1.) * clamp01(r + .5 - hypot(i + .5 - x, j + .5 - y));
        size_t q = (size_t)j * w + i; if (tint == 2) a[q] *= 1 - v / 255; else if (v > a[q]) a[q] = v, c[q] = tint;
      }
  }
};
static int shmN = 0;
static string shmName(int n) { return "/blackhole-" + to_string(getpid()) + "-" + to_string(n); }
static bool pending(int n) { return n > 0 && access(("/dev/shm" + shmName(n)).c_str(), F_OK) == 0; }
static string put(const Img &m, int x0, int y0, int w, int h, const string &keys) {   // passa un ritaglio a kitty con la memoria condivisa
  string name = shmName(++shmN); size_t n = (size_t)w * h * 4;
  int fd = shm_open(name.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
  if (fd < 0) return "";
  if (ftruncate(fd, n)) { close(fd); shm_unlink(name.c_str()); return ""; }
  uint8_t *p = (uint8_t *)mmap(0, n, PROT_WRITE, MAP_SHARED, fd, 0); close(fd);
  if (p == MAP_FAILED) { shm_unlink(name.c_str()); return ""; }
  static const uint8_t C[2][3] = {{242, 239, 232}, {169, 156, 255}};
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    size_t q = (size_t)(y + y0) * m.w + x + x0; uint8_t *o = p + ((size_t)y * w + x) * 4; bool in = y + y0 < m.h && x + x0 < m.w; const uint8_t *k = C[in ? m.c[q] : 0];
    o[0] = k[0]; o[1] = k[1]; o[2] = k[2]; o[3] = in ? m.a[q] : 0;
  }
  munmap(p, n);
  return "\e_G" + keys + ",f=32,t=s,q=2,s=" + to_string(w) + ",v=" + to_string(h) + ";" + b64(name) + "\e\\";
}

// ---- buco nero
struct Star { double r, a0, w, size, k; };              // w = angolo percorso in un secondo
static vector<Star> stars, ring; static mt19937 rng(11);
static int scene = 0; static double INC = 80 * M_PI / 180;
static double R() { return uniform_real_distribution<double>(0, 1)(rng); }
static void makeHole() {
  if (scene == 2) INC = 48 * M_PI / 180;
  const int N = scene == 1 ? 11000 : 21000;
  while ((int)stars.size() < N) {
    double r = 6 + (ROUT - 6) * pow(R(), 1.2), w = 13 / r;
    int m = max(1, (int)lround(2 * M_PI / (w * LOOP)));  // m copie uguali: dopo LOOP ognuna prende il posto della successiva
    double a = 2 * M_PI * R(), s = .75 + .35 * R(), k = .5 + .5 * R();
    for (int i = 0; i < m; i++) stars.push_back({r, a + 2 * M_PI * i / m, 2 * M_PI / m / LOOP, s, k});
  }
  for (int i = 0; i < 90; i++) ring.push_back({5.25, 2 * M_PI * i / 90, 2 * M_PI / 9 / LOOP, .7, .8});
}
// posizione (in unita' di M) e luminosita' di un puntino al tempo t
static double place(const Star &s, double t, double &X, double &Y) {
  double f = s.a0 - s.w * t, cp = sin(INC) * cos(f), ca = 1 - (1 - cp) * (1 - 2 / s.r);  // deviazione della luce (Beloborodov)
  double b = s.r * sqrt(max(0., 1 - ca * ca)) / sqrt(1 - 2 / s.r), x = -sin(f), y = -cos(f) * cos(INC), n = hypot(x, y) + 1e-9;
  X = b * x / n; Y = b * y / n;
  double z = (1 + pow(s.r, -1.5) * X * sin(INC)) / sqrt(1 - 3 / s.r);
  double fl = pow(s.r / 9, -1.9) * (1 - sqrt(5.6 / s.r)) * 3.2, edge = pow(1 - clamp01((s.r - 9) / (ROUT - 9)), 1.4);
  if (scene == 2) { fl = 1.1 * pow(s.r / 9, -.9) * (1 - sqrt(5.6 / s.r)) * 3.2; edge = pow(1 - clamp01((s.r - 12) / (ROUT - 12)), .8) * pow(.5 + .5 * sin(2 * f + 5 * log(s.r) + 2 * M_PI * t / LOOP), 1.6) * 1.5; }   // due bracci
  return fl / pow(z, 4) * edge * s.k * 2.1;
}
template <class F> static void hole(double t, double cx, double cy, double ppm, double rot, int tint, double hx, double hy, F out) {   // hx,hy: compagno che sta davanti
  double X, Y, c = cos(rot), s = sin(rot);
  auto o = [&](double sz, double l) { double x = cx + (X * c - Y * s) * ppm, y = cy - (X * s + Y * c) * ppm; if (hypot(x - hx, y - hy) > 5.1 * ppm) out(x, y, sz, l, tint); };
  for (auto &q : stars) { double l = place(q, t, X, Y); if (l > .01) o(q.size, l); }
  for (auto &q : ring) { double f = q.a0 + q.w * t; Y = q.r * sin(f); X = q.r * cos(f); if (Y > -1 || scene == 2) o(q.size, X < 0 ? .95 : .55); }
}

// ---- dati
static vector<pair<string, string>> info;
static string get(const char *k, int f = 0) {            // campo f del valore, separati da |
  for (auto &p : info) if (p.first == k) { size_t a = 0; while (f-- > 0) { a = p.second.find('|', a); if (a == string::npos) return ""; a++; } return p.second.substr(a, p.second.find('|', a) - a); }
  return "";
}
static double pct(const char *k, int f) { return clamp01(atof(get(k, f).c_str()) / 100); }
static void readInfo() {
  const char *env = getenv("BH_INFO"), *home = getenv("HOME");   // la shell passa i dati gia' pronti, cosi' fastfetch la riconosce
  string cmd = string("fastfetch -c ") + (home ? home : "") + "/.config/fastfetch/blackhole.jsonc --pipe true 2>/dev/null";
  FILE *f = env && *env ? fmemopen((void *)env, strlen(env), "r") : popen(cmd.c_str(), "r"); if (!f) return;
  char *b = 0; size_t n = 0;
  while (getline(&b, &n, f) > 0) { string l = b; while (!l.empty() && strchr("\r\n ", l.back())) l.pop_back(); size_t e = l.find('='); if (e != string::npos && e + 1 < l.size()) info.push_back({l.substr(0, e), l.substr(e + 1)}); }
  free(b); if (env && *env) fclose(f); else pclose(f);
}
static double load[4] = {-1, -1, -1, -1};                // CPU %, GPU %, gradi CPU, gradi GPU: li misura gia' la barra (arasaka-sys)
static void readLoad() {
  const char *r = getenv("XDG_RUNTIME_DIR"); FILE *f = r ? fopen((string(r) + "/arasaka-hist.tsv").c_str(), "r") : 0; if (!f) return;
  char b[512], last[512] = ""; while (fgets(b, sizeof b, f)) strcpy(last, b); fclose(f);
  double v[11]; char *p = last; for (double &x : v) x = strtod(p, &p);
  if (time(0) - v[0] < 30) load[0] = v[1], load[1] = v[3], load[2] = v[9], load[3] = v[10];
}
static string up() { string o; int d = atoi(get("up").c_str()), h = atoi(get("up", 1).c_str()), m = atoi(get("up", 2).c_str()); if (d) o += to_string(d) + "g "; if (d || h) o += to_string(h) + "h "; return o + to_string(m) + "m"; }
static string sub(string s, const char *a) { size_t p; while ((p = s.find(a)) != string::npos) s.erase(p, strlen(a)); return s; }
static string bar(double v, int n = 10) { string s; int k = lround(v * n); for (int i = 0; i < n; i++) s += i < k ? "▰" : "▱"; return s; }
static string perc(double v) { return to_string((int)lround(v * 100)) + "%"; }
static string num(double v, const char *u) { return v < 0 ? "--" : to_string((int)lround(v)) + u; }

// ---- scritte: riga, colonna, testo, stile (0 grigio, 1 bianco, 2 grassetto)
struct Text { int r, c; wstring w; int st; }; static vector<Text> T;
static wstring wide(const string &s) { wstring w; mbstate_t st{}; const char *p = s.c_str(), *e = p + s.size(); wchar_t c; while (p < e) { size_t k = mbrtowc(&c, p, e - p, &st); if (k == 0 || k > 8) { p++; st = {}; continue; } p += k; if (wcwidth(c) >= 0) w += c; } return w; }
static string utf(const wstring &w) { string s; char b[MB_LEN_MAX]; mbstate_t st{}; for (wchar_t c : w) { size_t n = wcrtomb(b, c, &st); if (n < 9) s.append(b, n); } return s; }
static int len(const wstring &w) { int n = 0; for (wchar_t c : w) n += max(0, wcwidth(c)); return n; }
static wstring cut(wstring w, int m) { if (len(w) <= m) return w; while (!w.empty() && len(w) > m - 1) w.pop_back(); return w + L'…'; }
static void add(int r, int c, const string &s, int st, int m = 200) { if (!s.empty()) T.push_back({r, c, cut(wide(s), m), st}); }
static void addR(int r, int end, const string &s, int st, int m = 200) { wstring w = cut(wide(s), m); if (!w.empty()) T.push_back({r, end - len(w), w, st}); }
static void addC(int r, int mid, const string &s, int st, int m = 200) { wstring w = cut(wide(s), m); if (!w.empty()) T.push_back({r, mid - len(w) / 2, w, st}); }
static string spaced(const char *s) { wstring o; for (wchar_t c : wide(s)) { o += c; o += L' '; } o.pop_back(); return utf(o); }
static const char *STY[3] = {"\e[38;2;128;128;140m", "\e[37m", "\e[1;97m"};

static string paint(const Text &t) { string s = STY[t.st]; int m = 0; for (wchar_t c : t.w) { int n = c == L'▰' ? 1 : c == L'▱' ? 2 : 0; if (n != m) s += "\e[0m" + string(n == 1 ? "\e[38;2;169;156;255m" : n == 2 ? "\e[38;2;74;74;84m" : STY[t.st]); m = n; s += utf({c}); } return s + "\e[0m"; }

struct Region { int r, c, rows, cols; bool anim; };      // riquadri di celle: quelli animati li fa girare kitty
struct Scene { int rows, cols; vector<Region> reg; };
static double cw, ch; static int sid = 0;               // sid: tema * 4 + scena
#include "temi.h"

static Scene layout(int cols) {
  Scene S; string song = get("song").empty() ? "" : "♪ " + get("song"); bool big = cols >= WIDE;
  string mem = get("mem") + " / " + get("mem", 1), dsk = get("disk") + " / " + get("disk", 1); double pm = pct("mem", 2), pd = pct("disk", 2), pb = pct("bat", 0);
  string bat = get("bat", 1); bat = bat.find("Discharging") != string::npos ? "a batteria" : bat.find("Charging") != string::npos ? "in carica" : "alla corrente";
  if (!big) {                                            // finestra stretta: elenco, con il buco nero se c'e' posto
    int c = cols >= 66 ? cols - 40 : 0, w = min(39, cols - c - 1), r = 1; add(r++, c, NOMI[sid], 2, w); r++;
    auto kv = [&](const char *k, const string &v) { if (v.empty() || v == " / ") return; add(r, c, k, 0); add(r++, c + 10, v, 1, w - 10); };
    kv("sistema", get("os")); kv("kernel", get("kernel")); kv("shell", get("shell")); r++;
    kv(sid > 3 ? "memoria" : "massa", bar(pm) + " " + perc(pm)); kv("disco", bar(pd) + " " + perc(pd)); if (!get("bat").empty()) kv("energia", bar(pb) + " " + perc(pb)); r++;
    kv(sid > 3 ? "acceso da" : "orbita", up()); kv(sid > 3 ? "musica" : "onda", song);
    S.rows = r + 1; S.cols = cols; if (c) S.reg = {{0, 0, S.rows, c - 2, true}}; return S;
  }
  if (sid > 2) return layoutTema(sid);
  S.cols = WIDE;
  if (scene == 0) {
    S.rows = 16; addC(0, 48, spaced("SINGOLARITÀ"), 2);
    auto L = [&](int r, const string &v, const string &k) { addR(r, 23, v, 2, 23); addR(r + 1, 23, k, 0, 23); };
    auto Rr = [&](int r, const string &v, const string &k) { add(r, 73, v, 2, 23); add(r + 1, 73, k, 0, 23); };
    L(3, get("os"), "sistema · " + get("os", 1)); L(7, up(), "orbita · acceso da"); L(11, get("shell"), "shell · " + get("term"));
    Rr(3, mem, "massa " + bar(pm, 9) + " " + perc(pm)); Rr(7, dsk, "disco " + bar(pd, 9) + " " + perc(pd));
    if (get("bat").empty()) Rr(11, get("kernel"), "nucleo"); else Rr(11, perc(pb) + " " + bat, "energia " + bar(pb, 9));
    addC(15, 48, song, 0, 60); S.reg = {{1, 24, 14, 48, true}};
  } else if (scene == 1) {
    S.rows = 17; add(0, 0, spaced("SISTEMA BINARIO"), 2); addR(0, 96, get("wm") + "  ·  " + get("display"), 0, 52);
    string cpu = sub(sub(sub(get("cpu"), "Intel(R) "), "(TM)"), "AMD "), gpu = sub(get("gpu"), " Laptop GPU");
    add(3, 0, "M₁ processore", 0); add(4, 0, cpu, 2, 23); add(5, 0, get("cpu", 1) + " core · " + get("cpu", 2), 1, 23);
    addR(3, 96, "scheda video M₂", 0); addR(4, 96, gpu, 2, 23); addR(5, 96, load[1] < 0 ? "a riposo" : "attiva", 1);
    if (load[0] >= 0) add(7, 0, bar(load[0] / 100, 8) + " " + num(load[0], "%") + "  " + num(load[2], "°"), 1);
    if (load[1] >= 0) addR(7, 96, num(load[3], "°") + "  " + num(load[1], "%") + " " + bar(load[1] / 100, 8), 1);
    add(15, 0, "massa", 0); add(15, 6, mem, 1); add(15, 29, "disco", 0); add(15, 35, dsk, 1); if (!get("bat").empty()) add(15, 62, "energia", 0), add(15, 70, perc(pb), 1); addR(15, 96, up(), 1); addR(15, 95 - len(wide(up())), "orbita", 0);
    add(16, 0, song, 0, 90); S.reg = {{1, 24, 10, 48, true}, {11, 0, 4, 96, true}};
  } else {
    S.rows = 16; add(8, 45, spaced("ORIZZONTE DEGLI EVENTI"), 2); char d[64]; time_t n = time(0); static const char *G[7] = {"domenica", "lunedì", "martedì", "mercoledì", "giovedì", "venerdì", "sabato"};
    strftime(d, sizeof d, "%d.%m.%Y", localtime(&n)); add(6, 45, string(G[localtime(&n)->tm_wday]) + " " + d + "  ·  acceso da " + up(), 0);
    auto kv = [&](int r, const char *m, const char *k, const string &v, double p) { add(r, 45, m, p > .85 && r < 12 ? 2 : 1); add(r, 47, k, 0); add(r, 57, v, 1, 26); addR(r, 90, perc(p), 2); };
    kv(10, "◯", "massa", mem, pm); kv(11, "◎", "disco", dsk, pd); if (!get("bat").empty()) kv(12, "◉", "energia", bat, pb);
    add(14, 45, song.empty() ? get("wm") : song, 0, 48); S.reg = {{0, 0, 16, 42, true}, {0, 44, 6, 40, false}};
  }
  return S;
}

// ---- disegno della scena al tempo t: out(x, y, grandezza, luce, tinta) in pixel
template <class F> static void emit(const Scene &S, double t, F out) {
  if (sid > 2) { emitTema(sid, S, t, out); return; }
  double W = S.cols * cw, H = S.rows * ch, tau = 2 * M_PI * t / LOOP;
  if (S.cols < WIDE) {
    if (S.reg.empty()) return;
    double w = S.reg[0].cols * cw, p = min(w / 68, H / 2 / (scene == 2 ? 25. : 20.)), y = H * (scene == 2 ? .5 : .56);
    if (scene == 1) { double a = M_PI * t / LOOP, x = 15.5 * p * cos(a), v = -5.5 * p * sin(a); if (v > 0) x = -x, v = -v; hole(t, w/2 - x, y + v, p/2, 0, 0, w/2 + x, y - v, out); hole(t, w/2 + x, y - v, p/2, 0, 0, 1e9, 1e9, out); }
    else hole(t, w / 2, y, p, 0, 0, 1e9, 1e9, out);
    return;
  }
  auto line = [&](initializer_list<pair<double, double>> P) {   // linea tratteggiata che scorre verso il buco nero, con un cerchietto in fondo
    auto a = P.begin(); double s = 7 * fr(t * 4 / LOOP);
    for (auto b = a + 1; b != P.end(); a = b++) { double dx = b->first - a->first, dy = b->second - a->second, l = hypot(dx, dy); for (; s < l; s += 7) out(a->first + dx * s / l, a->second + dy * s / l, .8, .55, 0); s -= l; }
    out(a->first, a->second, 9, 1, 2);
    for (int i = 0; i < 14; i++) { double q = 2 * M_PI * i / 14; out(a->first + 5 * cos(q), a->second + 5 * sin(q), .9, 1, 1); } out(a->first, a->second, 1.4, 1, 1);
  };
  auto sky = [&](int c, int rw, int cols, int rows, int n) { mt19937 g(5); auto U = [&] { return (g() % 10000) / 1e4; };
    for (int i = 0; i < n; i++) { double x = (c + U() * cols) * cw, y = (rw + U() * rows) * ch, f = U(), k = 1 + g() % 2, l = .16 + .5 * f * f; out(x, y, .6 + .5 * f, l * (.65 + .35 * sin(k * tau + 6.28 * U())), i % 9 == 0); } };
  if (scene == 0) {
    sky(24, 1, 48, 14, 90);
    double p = 48 * cw / 74, x = W / 2, y = ch * 9; hole(t, x, y, p, 0, 0, 1e9, 1e9, out);
    double l = 24.4 * cw, r = 71.6 * cw;
    line({{l, 3.5 * ch}, {l + 7 * cw, 3.5 * ch}, {x - 9 * p, y - 13 * p}}); line({{l, 7.5 * ch}, {l + 3 * cw, 7.5 * ch}, {x - 21 * p, y - 2 * p}}); line({{l, 11.5 * ch}, {l + 11 * cw, 11.5 * ch}, {x - 5 * p, y + 2.2 * p}});
    line({{r, 3.5 * ch}, {r - 9 * cw, 3.5 * ch}, {x + 3 * p, y - 3 * p}}); line({{r, 7.5 * ch}, {r - 3 * cw, 7.5 * ch}, {x + 21 * p, y - 2 * p}}); line({{r, 11.5 * ch}, {r - 7 * cw, 11.5 * ch}, {x + 11 * p, y + 3 * p}});
  } else if (scene == 1) {                               // M1 bianco, M2 lilla: un giro completo per ciclo
    sky(24, 1, 48, 10, 60);
    double p = 48 * cw / 74 * .6, X = W / 2, Y = ch * 6.6, x = -21 * p * cos(tau), v = 7.5 * p * sin(tau); bool f = v > 0;
    for (int i = 0; i < 120; i++) { double q = 2 * M_PI * i / 120 + tau / 120 * 4; double a = X + 21 * p * cos(q), b = Y + 7.5 * p * sin(q); if (hypot(a - X - x, b - Y - v) > 5.6 * p && hypot(a - X + x, b - Y + v) > 5.6 * p) out(a, b, .7, .28, 0); }       // orbita
    if (f) { hole(t, X - x, Y - v, p, 0, 1, X + x, Y + v, out); hole(t, X + x, Y + v, p, 0, 0, 1e9, 1e9, out); }
    else { hole(t, X + x, Y + v, p, 0, 0, X - x, Y - v, out); hole(t, X - x, Y - v, p, 0, 1, 1e9, 1e9, out); }
    for (int k = 0; k < 2; k++) for (double u = 0; u < 1; u += 1.7 / W) {   // onda gravitazionale: cresce, accelera, si spegne
      double g = u < .84 ? .12 + .88 * pow(u / .84, 3) : exp(-(u - .84) * 28), ph = 90 * (1 - pow(max(0., 1 - u * .93), .62)) - (k ? .55 : 0) - 2 * tau, yy = 13 * ch - sin(ph) * g * 1.75 * ch;
      out(u * W, yy, k ? .7 : 1, (k ? .35 : .9) * (.35 + .65 * g), k);
    }
  } else {
    double X = 21 * cw, Y = H / 2, Rm = min(X, Y) - 4, p = Rm * .77 / 33; hole(t, X, Y, p, 0, 0, 1e9, 1e9, out);
    double v[3] = {pct("bat", 0), pct("disk", 2), pct("mem", 2)};
    for (int k = 0; k < 3; k++) {                        // dall'esterno: energia, disco, massa. Le tacche piene sono la percentuale
      double r = Rm * (1 - .095 * k); int n = 180 - 18 * k;
      for (int i = 0; i < n; i++) { double u = (double)i / n, a = 2 * M_PI * u - M_PI / 2; bool on = u < v[k]; double sh = pow(.5 + .5 * cos(2 * M_PI * u * 3 - 2 * tau), 6);
        for (int m = 0; m < (on ? 3 : 1); m++) out(X + (r - 3.2 * m) * cos(a), Y + (r - 3.2 * m) * sin(a), on ? 1.15 : .6, on ? .62 + .38 * sh : .3, on && k == 0); }
    }
    static const char *D[11] = {"01110100011001110101110011000101110", "00100011000010000100001000010001110", "01110100010000100010001000100011111", "11111000100010000010000011000101110", "00010001100101010010111110001000010",
      "11111100001111000001000011000101110", "00110010001000011110100011000101110", "11111000010001000100010000100001000", "01110100011000101110100011000101110", "01110100011000101111000010001001100", "00000001000010000000001000010000000"};
    char c[8]; time_t now = time(0); strftime(c, sizeof c, "%H:%M", localtime(&now)); double g = ch * 4.4 / 7, x0 = 45 * cw + g / 2, y0 = ch * .9 + g / 2;   // orologio: ogni punto e' un grappolo di puntini
    for (int i = 0; c[i]; i++) { const char *q = D[c[i] == ':' ? 10 : c[i] - '0']; for (int k = 0; k < 35; k++) { double x = x0 + (i * 5.9 + k % 5) * g, y = y0 + k / 5 * g; bool on = q[k] == '1'; if (!on) { if (c[i] != ':') out(x, y, .8, .2, 0); continue; } out(x, y, g * .37 / max(.75, ch / 23), 1, c[i] == ':'); } }
  }
}

struct Grain { double x, y, delay; int row; double curl, k; size_t from; };
static vector<Grain> grains() {                          // i puntini che compongono le lettere
  vector<Grain> G; FcInit(); FcPattern *p = FcNameParse((const FcChar8 *)FONT);
  FcConfigSubstitute(0, p, FcMatchPattern); FcDefaultSubstitute(p); FcResult res; FcPattern *m = FcFontMatch(0, p, &res); FcChar8 *file = 0;
  FT_Library lib; FT_Face face;
  if (!m || FcPatternGetString(m, FC_FILE, 0, &file) != FcResultMatch || FT_Init_FreeType(&lib) || FT_New_Face(lib, (char *)file, 0, &face)) return G;
  FT_Set_Pixel_Sizes(face, 0, 200); FT_Load_Char(face, 'M', FT_LOAD_NO_HINTING);
  double size = 200 * cw / (face->glyph->advance.x / 64.); FT_Set_Char_Size(face, 0, size * 64, 72, 72);
  double asc = face->size->metrics.ascender / 64., tot = asc - face->size->metrics.descender / 64., base = (ch - tot) / 2 + asc;
  for (auto &t : T) {
    int col = t.c;
    for (wchar_t c : t.w) {
      if (c != L' ' && FT_Get_Char_Index(face, c) && !FT_Load_Char(face, c, FT_LOAD_RENDER | FT_LOAD_NO_HINTING)) {
        auto *g = face->glyph; auto &B = g->bitmap;
        for (unsigned y = 0; y < B.rows; y += 2) for (unsigned x = (y / 2) % 2; x < B.width; x += 2)
          if (B.buffer[y * B.pitch + x] > 90) G.push_back({col * cw + g->bitmap_left + x + .5, t.r * ch + base - g->bitmap_top + y + .5, FLY0 + t.r * ROWGAP + .15 * R(), t.r, (R() - .35) * 170, t.st ? 1 : .5, (size_t)(R() * 1e9)});
      }
      col += max(0, wcwidth(c));
    }
  }
  FT_Done_Face(face); FT_Done_FreeType(lib); return G;
}

// BH_FILM=file: senza terminale, scrive un giro intero di fotogrammi (larghezza, altezza, numero, poi RGB) per le demo; con BH_HANDOFF anche i puntini
static void film(const char *path) {
  cw = 11; ch = 23; Scene S = layout(getenv("BH_COLS") ? atoi(getenv("BH_COLS")) : 200); if (sid < 4) makeHole();
  int W = S.cols * cw, H = (S.rows + 1) * ch, N = LOOP * FPS; vector<uint8_t> txt((size_t)W * H * 3); vector<uint8_t> cov((size_t)W * H);
  FcInit(); FT_Library lib; FT_Init_FreeType(&lib); FT_Face fc[2] = {};
  for (int b = 0; b < 2; b++) { FcPattern *p = FcNameParse((const FcChar8 *)(string(FONT) + (b ? ":bold" : "")).c_str()); FcConfigSubstitute(0, p, FcMatchPattern); FcDefaultSubstitute(p); FcResult rs; FcPattern *m = FcFontMatch(0, p, &rs); FcChar8 *file = 0;
    if (!m || FcPatternGetString(m, FC_FILE, 0, &file) != FcResultMatch || FT_New_Face(lib, (char *)file, 0, &fc[b])) return; FT_Set_Char_Size(fc[b], 0, 19.2 * 64 * .97, 72, 72); }
  for (auto &t : T) { int c = t.c; FT_Face f = fc[t.st == 2]; for (wchar_t w : t.w) { uint32_t col = w == L'▰' ? 0xa99cff : w == L'▱' ? 0x4a4a54 : t.st == 0 ? 0x80808c : t.st == 1 ? 0xd8d6d0 : 0xffffff;
    if (!FT_Load_Char(f, w, FT_LOAD_RENDER)) { auto *g = f->glyph; int x0 = c * cw + g->bitmap_left, y0 = t.r * ch + 17 - g->bitmap_top; for (int y = 0; y < (int)g->bitmap.rows; y++) for (int x = 0; x < (int)g->bitmap.width; x++) { int X = x0 + x, Y = y0 + y; if (X < 0 || Y < 0 || X >= W || Y >= H) continue; size_t q = (size_t)Y * W + X; cov[q] = max(cov[q], g->bitmap.buffer[y * g->bitmap.pitch + x]); for (int k = 0; k < 3; k++) txt[q * 3 + k] = col >> (16 - 8 * k); } }
    c += max(0, wcwidth(w)); } }
  FILE *f = fopen(path, "wb"); if (!f) return; int hd[3] = {W, H, N}; fwrite(hd, 4, 3, f); vector<uint8_t> o((size_t)W * H * 3); const int C[2][3] = {{242, 239, 232}, {169, 156, 255}}, B[3] = {4, 4, 5};
  for (int i = 0; i < N; i++) { Img m(W, H); emit(S, i / (double)FPS, [&](double x, double y, double s, double l, int c) { m.dot(x, y, s, l, c); });
    for (size_t q = 0; q < cov.size(); q++) for (int k = 0; k < 3; k++) { int v = B[k] + (C[m.c[q]][k] - B[k]) * m.a[q] / 255; o[q * 3 + k] = v + (txt[q * 3 + k] - v) * cov[q] / 255; } fwrite(o.data(), 1, o.size(), f); }
  fclose(f);
  if (const char *ho = getenv("BH_HANDOFF")) if ((f = fopen(ho, "wb"))) { float h[2] = {0, 0}; fwrite(h, 4, 2, f); auto put1 = [&](double x, double y, double k, double row) { float q[4] = {(float)x, (float)y, (float)k, (float)row}; fwrite(q, 4, 4, f); };
    for (auto &g : grains()) put1(g.x, g.y, g.k, g.row / (double)S.rows);
    int i = 0; emit(S, 0, [&](double x, double y, double, double l, int c) { if (c < 2 && l > .12 && i++ % 2 == 0) put1(x, y, min(1., l), -1); }); fclose(f); }
}

int main(int argc, char **argv) {
  if (!setlocale(LC_CTYPE, "") || MB_CUR_MAX < 2) setlocale(LC_CTYPE, "C.UTF-8");
  if (const char *sc = getenv("BH_SCENE")) scene = max(0, min(3, atoi(sc)));
  if (const char *th = getenv("BH_THEME")) sid = max(0, min(3, atoi(th))) * 4; sid += scene; if (sid > 2) scene = 0;
  readInfo(); readLoad(); if (info.empty()) return 0;
  if (const char *fm = getenv("BH_FILM")) { film(fm); return 0; }
  const char *term = getenv("TERM"); winsize ws{}, w2{};
  bool ok = argc < 2 && isatty(0) && isatty(1) && term && !strcmp(term, "xterm-kitty") && !getenv("SSH_CONNECTION") && !getenv("TMUX");
  if (ok) for (int i = 0, same = 0; i < 25 && same < 4; i++) {          // la finestra si sta ancora aprendo: aspetta la misura definitiva
    ioctl(1, TIOCGWINSZ, &ws); same = ws.ws_col == w2.ws_col && ws.ws_row == w2.ws_row && ws.ws_xpixel ? same + 1 : 0; w2 = ws; usleep(20000);
  }
  cw = ws.ws_col ? ws.ws_xpixel / (double)ws.ws_col : 0; ch = ws.ws_row ? ws.ws_ypixel / (double)ws.ws_row : 0;
  if (cw < 3 || ws.ws_col < 30) ok = false;
  Scene S = layout(ok ? ws.ws_col : 60); int rows = S.rows + 2;
  if (ok && ws.ws_row < rows + 2) { T.clear(); S = layout(min<int>(ws.ws_col, 65)); rows = S.rows + 2; ok = ws.ws_row >= rows + 1; }
  if (!ok) { stable_sort(T.begin(), T.end(), [](const Text &a, const Text &b) { return a.r != b.r ? a.r < b.r : a.c < b.c; }); int r = 0, c = 0; for (auto &t : T) { while (r < t.r) out("\n"), r++, c = 0; out(string(max(0, t.c - c), ' ') + STY[t.st] + utf(t.w) + "\e[0m"); c = t.c + len(t.w); } out("\n"); return 0; }

  termios old, raw; tcgetattr(0, &old); raw = old; raw.c_lflag &= ~(ICANON | ECHO); tcsetattr(0, TCSANOW, &raw);
  struct sigaction sa{}; sa.sa_handler = [](int) { stop_ = 1; }; sigaction(SIGINT, &sa, 0); sigaction(SIGTERM, &sa, 0); sigaction(SIGHUP, &sa, 0);
  signal(SIGWINCH, [](int) { winch = 1; });
  auto skip = [] { pollfd p{0, POLLIN, 0}; return stop_ || winch || poll(&p, 1, 0) > 0; };    // il tasto premuto resta per la shell

  if (sid < 4) makeHole();
  int W = min<int>(ws.ws_xpixel, S.cols * cw), H = S.rows * ch; double px = max(.75, ch / 23);
  auto draw = [&](Img &m, double t, double k) { emit(S, t, [&](double x, double y, double s, double l, int c) { m.dot(x, y, px * s, k * l, c); }); };
  auto G = grains();
  vector<double> land(S.rows + 1, FLY0); for (auto &g : G) land[g.row] = max(land[g.row], g.delay + FLY);
  double end = 0; for (double x : land) end = max(end, x + FADE);
  if (const char *ho = getenv("BH_HANDOFF")) {            // aperto da blackhole-open: l'animazione la fa lo sfondo
    end = 0; string tmp = string(ho) + ".tmp"; const char *us = strrchr(ho, '-');
    FILE *f = us && atoi(us + 1) > 1 && !kill(atoi(us + 1), 0) ? fopen(tmp.c_str(), "wb") : 0;   // animazione saltata: niente file
    if (f) {
      float h[2] = {(float)ws.ws_xpixel, (float)ws.ws_ypixel}; fwrite(h, 4, 2, f);
      auto put1 = [&](double x, double y, double k, double row) { float q[4] = {(float)x, (float)y, (float)k, (float)row}; fwrite(q, 4, 4, f); };
      for (auto &g : G) put1(g.x, g.y, g.k, g.row / (double)S.rows);
      int i = 0; emit(S, 0, [&](double x, double y, double, double l, int c) { if (c < 2 && l > .12 && i++ % 2 == 0) put1(x, y, min(1., l), -1); });
      fclose(f); rename(tmp.c_str(), ho);
    }
    unsetenv("BH_HANDOFF");
  }
  if (getenv("BH_STATIC")) end = 0;
  out("\e[?25l" + string(rows, '\n') + "\e[" + to_string(rows) + "A\r\e7");
  auto at = [](int r, int c) { return "\e8" + (r ? "\e[" + to_string(r) + "B" : "") + (c ? "\e[" + to_string(c) + "C" : ""); };
  auto line = [&](int r) { string s; for (auto &t : T) if (t.r == r) s += at(r, t.c) + paint(t); return s; };

  const int id = 1000 + getpid() % 100000 * 8; int cur = 0; vector<char> shown(S.rows + 1, 0); double t = 0; vector<pair<float, float>> src;
  auto T0 = chrono::steady_clock::now();
  while (t < end && !skip()) {
    t = chrono::duration<double>(chrono::steady_clock::now() - T0).count();
    if (pending(shmN)) { usleep(2000); continue; }        // kitty non ha ancora letto il fotogramma: non accumulare
    Img m(W, H); double in = ease(t / .6), sx = S.reg.empty() ? W / 2. : (S.reg[0].c + S.reg[0].cols / 2.) * cw, sy = H / 2.; src.clear();
    emit(S, t, [&](double x, double y, double s, double l, int c) { x = sx + (x - sx) * (.25 + .75 * in); y = sy + (y - sy) * (.25 + .75 * in); m.dot(x, y, px * s, in * l, c); if (l > .2 && c < 2) src.push_back({x, y}); });   // nasce dal centro
    string s = "\e[?2026h";
    for (int r = 0; r <= S.rows; r++) if (!shown[r] && t >= land[r]) { shown[r] = 1; s += line(r); }
    for (auto &g : G) {
      double e = ease((t - g.delay) / FLY); if (e <= 0) continue;
      auto o = src.empty() ? pair<float, float>(W / 2, H / 2) : src[g.from % src.size()];
      double dx = g.x - o.first, dy = g.y - o.second, d = hypot(dx, dy) + 1e-6, c = g.curl * sin(M_PI * e);
      m.dot(o.first + dx * e - dy / d * c, o.second + dy * e + dx / d * c, px * .85, (g.k + (1 - g.k) * (1 - e)) * (1 - clamp01((t - land[g.row]) / FADE)));
    }
    int next = cur == 1 ? 2 : 1;
    s += "\e8" + put(m, 0, 0, W, H, "a=T,C=1,p=1,i=" + to_string(id + next));
    if (cur) s += "\e_Ga=d,d=I,q=2,i=" + to_string(id + cur) + "\e\\";
    out(s + "\e[?2026l"); cur = next; usleep(8000);
  }
  winsize w3{}; ioctl(1, TIOCGWINSZ, &w3);
  if (!stop_ && (w3.ws_col != ws.ws_col || w3.ws_row != ws.ws_row)) {   // finestra ridimensionata a meta': ridisegna subito il finale
    out("\e_Ga=d,d=A,q=2\e\\\e[2J\e[H\e[?25h"); tcsetattr(0, TCSANOW, &old);
    setenv("BH_STATIC", "1", 1); execv("/proc/self/exe", argv);
  }
  // finale: scritte vere e riquadri che continuano a girare da soli (li anima kitty, questo programma esce)
  string s = "\e[?2026h"; for (int r = 0; r <= S.rows; r++) if (!shown[r]) s += line(r);
  const int F = LOOP * FPS; string z = to_string(1000 / FPS);
  auto rect = [&](const Region &g, int &x, int &y, int &w, int &h) { x = lround(g.c * cw); y = lround(g.r * ch); w = min<int>(lround(g.cols * cw), W - x); h = min<int>(lround(g.rows * ch), H - y); };
  auto frame = [&](int i) { Img m(W, H); draw(m, t + i / (double)FPS, 1); return m; };
  int x, y, w, h; { Img m = frame(0); for (size_t k = 0; k < S.reg.size(); k++) { rect(S.reg[k], x, y, w, h); s += at(S.reg[k].r, S.reg[k].c) + put(m, x, y, w, h, "a=T,C=1,p=1,i=" + to_string(id + 3 + k)); } }
  if (cur) s += "\e_Ga=d,d=I,q=2,i=" + to_string(id + cur) + "\e\\";
  s += at(rows - 1, 0) + "\r\e[?25h\e[?2026l"; out(s);
  if (!stop_ && !S.reg.empty()) {
    for (size_t k = 0; k < S.reg.size(); k++) if (S.reg[k].anim) out("\e_Ga=a,q=2,i=" + to_string(id + 3 + k) + ",r=1,z=" + z + "\e\\");
    tcsetattr(0, TCSANOW, &old);
    if (fork() == 0) {                                   // i fotogrammi si calcolano in sottofondo: il prompt e' gia' pronto
      setsid(); signal(SIGINT, SIG_IGN); shmN = 0;
      for (int i = 1; i < F; i++) {
        Img m = frame(i);
        for (int k = 0; pending(shmN) && k < 500 && !stop_; k++) usleep(2000);
        if (stop_ || pending(shmN) || !isatty(1)) { for (int k = max(1, shmN - 4); k <= shmN; k++) shm_unlink(shmName(k).c_str()); _exit(0); }   // terminale chiuso: non lasciare niente in memoria
        string p; for (size_t k = 0; k < S.reg.size(); k++) if (S.reg[k].anim) { rect(S.reg[k], x, y, w, h); p += put(m, x, y, w, h, "a=f,i=" + to_string(id + 3 + k) + ",z=" + z); }
        out(p);
      }
      string p; for (size_t k = 0; k < S.reg.size(); k++) if (S.reg[k].anim) p += "\e_Ga=a,q=2,s=3,v=" + to_string(REPEAT + 1) + ",i=" + to_string(id + 3 + k) + "\e\\"; out(p);
      for (int k = 0; pending(shmN) && k < 500; k++) usleep(2000);
      for (int k = max(1, shmN - 4); k <= shmN; k++) shm_unlink(shmName(k).c_str());
      _exit(0);
    }
  }
  if (stop_ || !isatty(1)) { usleep(60000); for (int k = 1; k <= shmN; k++) shm_unlink(shmName(k).c_str()); }   // chiuso a meta': pulisci
  tcsetattr(0, TCSANOW, &old);
}
