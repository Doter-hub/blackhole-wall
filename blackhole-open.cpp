// Super+Q: il buco nero dello sfondo si mette in moto e i suoi puntini costruiscono il terminale.
//   blackhole-open [opzioni per kitty]
// Quattro animazioni, a caso e mai due volte la stessa di fila (BH_ANIM=0..3 per sceglierla):
//   0 collasso: il disco viene risucchiato, il buco nero si riduce a un punto ed esplode
//   1 fusione:  arriva un secondo buco nero, si girano attorno risucchiandosi, si fondono ed esplodono
//   2 getti:    il buco nero divora il disco e spara due getti che ricadono a formare il terminale
//   3 caduta:   ci si cade dentro, l'ombra inghiotte lo schermo e i puntini tornano a spirale da fuori
// Se l'animazione e' gia' in corso (Super+Q+Q) la interrompe: il terminale appare subito.
// Due superfici: una sopra lo sfondo (sotto le finestre) e una sopra a tutto, trasparente, per i puntini in volo.
// Il terminale vero si apre subito, coperto finche' i puntini non l'hanno composto: se questo programma muore, resta il terminale.
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>
#include "layer-shell.h"
#include "viewporter.h"
using namespace std;

const double BOOM[4] = {1.35, 2.7, .95, 1.55};                    // quando esplode (secondi)
const float FLY = .95, SPREAD = .4, REVEAL = .22, BACK = .5;  // volo dei puntini, scaglionamento, comparsa del terminale, ritorno dello sfondo
static double clamp01(double x) { return min(1., max(0., x)); }
static double smooth(double a, double b, double x) { x = clamp01((x - a) / (b - a)); return x * x * (3 - 2 * x); }

// ---- Hyprland
static string hypr(const string &cmd) {
  const char *r = getenv("XDG_RUNTIME_DIR"), *h = getenv("HYPRLAND_INSTANCE_SIGNATURE"); if (!r || !h) return "";
  sockaddr_un a{}; a.sun_family = AF_UNIX; snprintf(a.sun_path, sizeof a.sun_path, "%s/hypr/%s/.socket.sock", r, h);
  int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); string o; char b[8192]; ssize_t n;
  if (connect(s, (sockaddr *)&a, sizeof a) == 0 && write(s, cmd.data(), cmd.size()) > 0) while ((n = read(s, b, sizeof b)) > 0) o.append(b, n);
  close(s); return o;
}
static double num(const string &j, const char *key, size_t from) { size_t p = j.find(string("\"") + key + "\":", from); return p == string::npos ? 0 : atof(j.c_str() + p + strlen(key) + 3); }
struct Mon { string name; double x, y, w, h, s; } mon;
static bool findMon(const char *want) {
  string j = hypr("j/monitors"); size_t p = 0;
  while ((p = j.find("\"id\":", p)) != string::npos) {
    size_t a = j.find("\"name\": \"", p) + 9, e = j.find("\n},", p); string n = j.substr(a, j.find('"', a) - a), blk = j.substr(p, e == string::npos ? e : e - p);
    if (want ? n == want : blk.find("\"focused\": true") != string::npos) {
      mon = {n, num(blk, "x", 0), num(blk, "y", 0), num(blk, "width", 0), num(blk, "height", 0), num(blk, "scale", 0)}; return mon.w > 0 && mon.s > 0;
    }
    if (e == string::npos) break; p = e;
  }
  return false;
}
static bool findWin(pid_t pid, float R[4]) {             // posizione finale della finestra, in pixel veri
  string j = hypr("j/clients"); size_t p = j.find("\"pid\": " + to_string(pid) + ","); if (p == string::npos) return false;
  size_t a = j.rfind("\"at\": [", p), z = j.rfind("\"size\": [", p); if (a == string::npos || z == string::npos) return false;
  double x, y, w, h; if (sscanf(j.c_str() + a, "\"at\": [%lf, %lf", &x, &y) != 2 || sscanf(j.c_str() + z, "\"size\": [%lf, %lf", &w, &h) != 2) return false;
  R[0] = (x - mon.x) * mon.s; R[1] = (y - mon.y) * mon.s; R[2] = w * mon.s; R[3] = h * mon.s; return w > 1 && h > 1;
}

// ---- Wayland
static wl_compositor *comp; static zwlr_layer_shell_v1 *shell; static wp_viewporter *vpr; static wl_output *out_;
struct Surf { wl_surface *s; zwlr_layer_surface_v1 *l; wp_viewport *v; wl_egl_window *w; EGLSurface e; bool ready = false; };
static void nameEv(void *d, wl_output *o, const char *n) { if (mon.name == n) out_ = o; }
static const wl_output_listener outL = {[](void *, wl_output *, int, int, int, int, int, const char *, const char *, int) {},
  [](void *, wl_output *, uint32_t, int, int, int) {}, [](void *, wl_output *) {}, [](void *, wl_output *, int) {}, nameEv, [](void *, wl_output *, const char *) {}};
static const wl_registry_listener regL = {[](void *, wl_registry *r, uint32_t n, const char *i, uint32_t v) {
  if (!strcmp(i, "wl_compositor")) comp = (wl_compositor *)wl_registry_bind(r, n, &wl_compositor_interface, 4);
  else if (!strcmp(i, "zwlr_layer_shell_v1")) shell = (zwlr_layer_shell_v1 *)wl_registry_bind(r, n, &zwlr_layer_shell_v1_interface, 1);
  else if (!strcmp(i, "wp_viewporter")) vpr = (wp_viewporter *)wl_registry_bind(r, n, &wp_viewporter_interface, 1);
  else if (!strcmp(i, "wl_output") && v >= 4) wl_output_add_listener((wl_output *)wl_registry_bind(r, n, &wl_output_interface, 4), &outL, 0);
}, [](void *, wl_registry *, uint32_t) {}};
static const zwlr_layer_surface_v1_listener layL = {[](void *d, zwlr_layer_surface_v1 *l, uint32_t s, uint32_t w, uint32_t h) {
  Surf *S = (Surf *)d; zwlr_layer_surface_v1_ack_configure(l, s); wp_viewport_set_destination(S->v, w, h); S->ready = true;
}, [](void *, zwlr_layer_surface_v1 *) { exit(0); }};
static void makeSurf(Surf &S, int layer) {
  S.s = wl_compositor_create_surface(comp); S.v = wp_viewporter_get_viewport(vpr, S.s);
  wl_region *r = wl_compositor_create_region(comp); wl_surface_set_input_region(S.s, r); wl_region_destroy(r);   // i clic passano sotto
  S.l = zwlr_layer_shell_v1_get_layer_surface(shell, S.s, out_, layer, "blackhole");
  zwlr_layer_surface_v1_set_anchor(S.l, 15); zwlr_layer_surface_v1_set_exclusive_zone(S.l, -1);
  zwlr_layer_surface_v1_add_listener(S.l, &layL, &S); wl_surface_commit(S.s);
}

// ---- disegno
// R: >0 raggio sul disco, 0 stella fissa, -1 anello di luce (x,y dal centro). type: 0 puntino dello sfondo, 1 disco in moto, 2 in volo, 3 detriti, 4 lampo
struct V { float R, f, x, y, size, a, hole, type, tx, ty, delay, seed; };
static const char *VS = R"(#version 300 es
precision highp float; precision highp int;
layout(location=0) in vec4 p; layout(location=1) in vec4 q; layout(location=2) in vec4 g;
uniform vec2 res; uniform vec3 map; uniform vec4 H[2];      // buchi neri: centro, scala, opacita'
uniform vec4 win; uniform float spin, mixv, boom, scene, dust, eat, pull, sep, bend; uniform int mode, anim;
out float al; out float rad; out float soft;
const float INC = 1.413716694, PPM = 40.; const vec2 C = vec2(1382.4, 848.);
float ease(float x) { x = clamp(x, 0., 1.); return x*x*x*(x*(6.*x - 15.) + 10.); }
float h1(float n) { return fract(sin(n*127.1)*43758.5453); }
vec2 disc(float r, float f, float r0, out float lum) {
  float ca = 1. - (1. - sin(INC)*cos(f))*(1. - 2./r), b = r*sqrt(max(0., 1. - ca*ca))/sqrt(1. - 2./r);
  vec2 d = vec2(-sin(f), -cos(f)*cos(INC)), P = b*d/(length(d) + 1e-6);
  float z = (1. + pow(r0, -1.5)*clamp(P.x, -r0, r0)*sin(INC))/sqrt(1. - 3./r0);
  lum = 11.*pow(r0/9., -1.9)*(1. - sqrt(5.6/r0))/pow(z, 4.)*pow(1. - clamp((r0 - 8.)/38., 0., 1.), 1.5);
  return vec2(P.x, -P.y)*PPM;
}
void main() {
  vec2 P; al = 0.; soft = 0.; float size = q.x; int h = int(q.z + .5), ty = int(q.w + .5);
  if (ty < 2) {
    if (p.x > 0.) {                                          // disco: chi e' vicino cade per primo, girando sempre piu' in fretta
      float lum, k = clamp(eat*1.7 - (p.x - 6.)/40.*.7, 0., 1.), r = max(3.2, p.x*(1. - k*k));
      vec2 D = disc(r, p.y - 25./p.x*spin - 7.*k*k, p.x, lum);
      if (ty == 0) D += p.zw*(1. - k);
      P = H[h].xy + D*H[h].z;
      if (anim == 1) {                                       // marea: la parte esterna viene strappata dall'altro buco nero
        float lim = sep/(PPM*H[h].z*2.6), t = smoothstep(lim*.7, lim*1.9, p.x);
        P += (H[1 - h].xy - P)*t*(.35 + .45*h1(p.y + p.x))*bend;
      }
      al = ty == 0 ? q.y*(1. - clamp(mixv*2. - 1., 0., 1.)) : min(1., lum*q.y*(1. + 2.5*k))*min(1., mixv*2.);
      al *= smoothstep(3.3, 5.9, r)*H[h].w;
    } else if (p.x < 0.) { P = H[h].xy + p.zw*H[h].z; al = q.y*H[h].w; }
    else {                                                   // stelle: la gravita' ne piega la luce, alla fine cadono anche loro
      vec2 d0 = p.zw - C; float l0 = length(d0) + 1., n = h1(p.z + p.w*3.1);   // girano attorno e scendono piano
      float an = -spin*(.10 + 90./(l0 + 250.))*(.7 + .6*n), cs = cos(an), sn = sin(an);
      P = C + mat2(cs, sn, -sn, cs)*d0*(1. - .05*spin*n); al = q.y*(1. + min(1., spin)*.6*sin(spin*7.*(.5 + n) + n*40.));
      if (anim == 3) P = H[0].xy + (P - H[0].xy)*(1. + .35*(H[0].z - 1.)*(.5 + n));
      for (int i = 0; i < 2; i++) { vec2 d = P - H[i].xy; float l = length(d) + 1.; P += d/l*min(260., 34000.*H[i].z*H[i].z/l)*bend*H[i].w; }
      float k = clamp(pull*1.8 - length(P - H[0].xy)/1700.*.8, 0., 1.); P = mix(P, H[0].xy, k*k*k); al *= 1. - smoothstep(.85, 1., k);
    }
    for (int i = 0; i < 2; i++) if ((i != h || p.x == 0.) && bend > 0. && H[i].w > .5 && length(P - H[i].xy) < 205.*H[i].z) al = 0.;   // dietro all'ombra non si vede
    al *= scene; if (anim == 3) size *= min(2.2, pow(max(H[0].z, 1.), .4));
  } else {
    float a = 6.2831853*h1(g.w), b = h1(g.w + 7.3), x = boom; vec2 dir = vec2(cos(a), sin(a)), O = H[0].xy;
    if (anim == 2) {                                         // getti: verso l'alto e il basso, per un po' di tempo
      x -= h1(g.w + 3.1)*.45; float sg = h1(g.w + 5.7) < .5 ? -1. : 1.;
      dir = vec2((h1(g.w + 9.9) - .5)*.34 + .07*sin(b*20. + boom*9.), sg);
    }
    if (ty == 4) { P = O; soft = 1.; size = 520.; al = anim == 2 ? .5*exp(-5.*max(boom, 0.)) : .95*exp(-8.*max(boom, 0.)); if (boom < 0.) al = 0.; }
    else if (x > 0.) {
      float go = 1. - exp(-4.2*x);
      if (ty == 3) {                                         // detriti: un terzo forma l'onda d'urto
        float sp = anim == 3 ? 200. + 2600.*b : anim == 2 ? 300. + 1100.*b : (b < .33 ? 1500. + 40.*h1(g.w + 2.) : 250. + 1700.*b*b);
        P = O + dir*sp*go; al = q.y*exp(-2.6*x)*dust;
      } else {
        P = O + dir*(anim == 2 ? 250. + 750.*b : 160. + 900.*sqrt(b))*go;
        float e = ease((boom - g.z)/0.95); vec2 G = g.xy;
        if (p.x > 0.) {                                      // cornice: i puntini scorrono lungo il bordo
          float s = mod(p.y + boom*(260. + 240.*h1(g.w + 4.4)), 2.*(win.z + win.w)); vec2 j = (vec2(h1(g.w + 1.7), h1(g.w + 2.9)) - .5)*3.;
          G = win.xy + j + (s < win.z ? vec2(s, 0.) : s < win.z + win.w ? vec2(win.z, s - win.z) : s < 2.*win.z + win.w ? vec2(2.*win.z + win.w - s, win.w) : vec2(0., 2.*(win.z + win.w) - s));
        }
        if (anim == 3) { float w = a - 1.6*boom; P = O + vec2(cos(w), sin(w))*(1750. + 500.*b)*(1. - .25*go); }
        vec2 T = (G - map.xy)/map.z, d = T - P;
        P += d*e + vec2(-d.y, d.x)*.22*sin(3.14159265*e);     // curva arrivando
        al = mix(1., q.y, e)*dust; size = mix(size*1.2, 1.05/map.z, e);
      }
    }
  }
  if ((mode == 1) != (ty > 1) || al < .004) { gl_Position = vec4(9.); gl_PointSize = 1.; return; }
  P = P*map.z + map.xy; rad = size*map.z; gl_PointSize = 2.*rad + 3.; gl_Position = vec4(P.x/res.x*2. - 1., 1. - P.y/res.y*2., 0., 1.);
})";
static const char *FS = R"(#version 300 es
precision highp float; precision highp int; in float al; in float rad; in float soft; out vec4 o; const vec3 B = vec3(4., 4., 5.)/255., C = vec3(242., 239., 232.)/255.;
uniform int mode;
void main() {
  float k = al*clamp(rad + .5 - length(gl_PointCoord - .5)*(2.*rad + 3.), 0., 1.); if (soft > .5) k = al*pow(max(0., 1. - 2.*length(gl_PointCoord - .5)), 3.); if (k < .003) discard;
  o = mode == 1 ? vec4(C*k, k) : vec4(mix(B, C, k), 1.);
})";
static GLuint sh(GLenum t, const char *s) {
  GLuint i = glCreateShader(t); glShaderSource(i, 1, &s, 0); glCompileShader(i); GLint ok; glGetShaderiv(i, GL_COMPILE_STATUS, &ok);
  if (!ok) { char b[2000]; glGetShaderInfoLog(i, 2000, 0, b); fprintf(stderr, "%s\n", b); exit(1); } return i;
}

static char **kargs; static const char *hoPath; static volatile pid_t kid = 0;
static void spawn() {                                   // SIGTERM (secondo Super+Q) aspetta che kid sia scritto: altrimenti si aprono due terminali
  sigset_t m, old; sigemptyset(&m); sigaddset(&m, SIGTERM); sigprocmask(SIG_BLOCK, &m, &old);
  if (kid) { sigprocmask(SIG_SETMASK, &old, 0); return; }
  pid_t p = fork(); if (p == 0) { signal(SIGTERM, SIG_DFL); sigprocmask(SIG_SETMASK, &old, 0); alarm(0); setsid(); execvp("kitty", kargs); _exit(127); }
  kid = p; sigprocmask(SIG_SETMASK, &old, 0);
}

int main(int argc, char **argv) {
  string run = getenv("XDG_RUNTIME_DIR") ? getenv("XDG_RUNTIME_DIR") : "/tmp", home = getenv("HOME") ? getenv("HOME") : "";
  int lk = open((run + "/blackhole-open.lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
  if (flock(lk, LOCK_EX | LOCK_NB)) {                    // gia' in corso: salta l'animazione, non aprire un altro terminale
    char b[32] = {}; for (int i = 0; i < 50 && pread(lk, b, 31, 0) <= 0; i++) usleep(2000);
    int p = atoi(b); if (p > 1) kill(p, SIGTERM); return 0;
  }
  const char *sl = getenv("BH_SLOW"); double slow = sl ? max(1., atof(sl)) : 1;    // rallentatore, per registrare le demo
  if (ftruncate(lk, 0)) {} dprintf(lk, "%d\n", getpid()); alarm(7 * slow);
  int anim = -1; { string lp = run + "/blackhole-last"; FILE *l = fopen(lp.c_str(), "r"); int old = -1; if (l) { if (fscanf(l, "%d", &old) != 1) old = -1; fclose(l); }
    random_device rd; if (const char *a = getenv("BH_ANIM")) anim = clamp(atoi(a), 0, 3); else if (old < 0 || old > 3) anim = rd() % 4; else anim = (old + 1 + rd() % 3) % 4;
    if ((l = fopen(lp.c_str(), "w"))) { fprintf(l, "%d\n", anim); fclose(l); } }
  string ho = run + "/blackhole-" + to_string(getpid()) + ".bin";
  // il terminale parte quando lo sfondo in movimento e' pronto; se qualcosa va storto (o si preme di nuovo Q) parte comunque
  setenv("BH_HANDOFF", ho.c_str(), 1); setenv("BH_SCENE", to_string(anim == 3 ? 2 : anim == 2 ? random_device{}() % 3 : anim).c_str(), 1); vector<char *> args = {(char *)"kitty"}; for (int i = 1; i < argc; i++) args.push_back(argv[i]); args.push_back(0);
  kargs = args.data(); hoPath = ho.c_str(); atexit(spawn); signal(SIGTERM, [](int) { spawn(); unlink(hoPath); _exit(0); });
  auto T0 = chrono::steady_clock::now(); auto since = [&] { return chrono::duration<double>(chrono::steady_clock::now() - T0).count(); };
  // puntini dello sfondo + disco in moto
  vector<V> pts; FILE *f = fopen((home + "/.local/share/blackhole/dots.bin").c_str(), "rb"); if (!f || !findMon(getenv("BH_OUTPUT"))) return 0;
  float d[6]; mt19937 g(5); auto R = [&] { return uniform_real_distribution<float>(0, 1)(g); };
  auto disc = [](double r, double a, double &X, double &Y) {
    const double I = 1.413716694; double ca = 1 - (1 - sin(I) * cos(a)) * (1 - 2 / r), b = r * sqrt(max(0., 1 - ca * ca)) / sqrt(1 - 2 / r), x = -sin(a), y = -cos(a) * cos(I), n = hypot(x, y) + 1e-6;
    X = 1382.4 + b * x / n * 40; Y = 848 - b * y / n * 40;
  };
  while (fread(d, 4, 6, f) == 6) {
    V v{d[4], d[5], d[0], d[1], d[2], d[3], 0, 0, 0, 0, 0, 0};
    if (d[4] > 0) { double X, Y; disc(d[4], d[5], X, Y); v.x = d[0] - X; v.y = d[1] - Y; }   // parte esattamente dov'e' nello sfondo
    else if (hypot(d[0] - 1382.4, d[1] - 848) < 262 && d[1] < 885) { v.R = -1; v.x = d[0] - 1382.4; v.y = d[1] - 848; }   // anello di luce
    pts.push_back(v);
  }
  fclose(f);
  for (int i = 0; i < (anim == 1 ? 130000 : 90000); i++) pts.push_back({6 + 40 * powf(R(), 1.25f), 6.2831853f * R(), 0, 0, 1.0f + .45f * R(), .45f + .55f * R(), i < 90000 ? 0.f : 1.f, 1, 0, 0, 0, 0});
  if (anim == 1) for (int i = 0; i < 260; i++) { float a = 3.1415927f * i / 259; pts.push_back({-1, 0, -210 * cosf(a), -210 * sinf(a), 1.3f, .8f, 1, 0, 0, 0, 0, 0}); }
  size_t nScene = pts.size(), nFly = 0;

  wl_display *dpy = wl_display_connect(0); if (!dpy) return 0;
  wl_registry_add_listener(wl_display_get_registry(dpy), &regL, 0); wl_display_roundtrip(dpy); wl_display_roundtrip(dpy);
  if (!comp || !shell || !vpr || !out_) return 0;
  Surf lo, hi; makeSurf(lo, 1); makeSurf(hi, 3); while (!lo.ready || !hi.ready) if (wl_display_dispatch(dpy) < 0) return 0;
  double tw = since();
  EGLDisplay ed = eglGetDisplay((EGLNativeDisplayType)dpy); eglInitialize(ed, 0, 0); eglBindAPI(EGL_OPENGL_ES_API);
  EGLint ca[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE}, xa[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE}, nc;
  EGLConfig cfg; if (!eglChooseConfig(ed, ca, &cfg, 1, &nc) || nc < 1) return 0;
  EGLContext cx = eglCreateContext(ed, cfg, EGL_NO_CONTEXT, xa); int W = mon.w, H = mon.h;
  for (Surf *s : {&lo, &hi}) { s->w = wl_egl_window_create(s->s, W, H); s->e = eglCreateWindowSurface(ed, cfg, (EGLNativeWindowType)s->w, 0); eglMakeCurrent(ed, s->e, s->e, cx); eglSwapInterval(ed, 0); }
  GLuint pr = glCreateProgram(); glAttachShader(pr, sh(GL_VERTEX_SHADER, VS)); glAttachShader(pr, sh(GL_FRAGMENT_SHADER, FS)); glLinkProgram(pr); GLint lok; glGetProgramiv(pr, GL_LINK_STATUS, &lok);
  if (!lok) { char b[2000]; glGetProgramInfoLog(pr, 2000, 0, b); fprintf(stderr, "%s\n", b); return 0; }
  glUseProgram(pr);
  auto U = [&](const char *n) { return glGetUniformLocation(pr, n); };
  GLuint vb; glGenBuffers(1, &vb); glBindBuffer(GL_ARRAY_BUFFER, vb); glBufferData(GL_ARRAY_BUFFER, pts.size() * sizeof(V), pts.data(), GL_STATIC_DRAW);
  for (int i = 0; i < 3; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, 4, GL_FLOAT, 0, sizeof(V), (void *)(size_t)(i * 16)); }
  glEnable(GL_BLEND); glBlendEquation(GL_MAX); glViewport(0, 0, W, H);
  double sc = max(W / 2560., H / 1600.); glUniform2f(U("res"), W, H); glUniform3f(U("map"), (W - 2560 * sc) / 2, (H - 1600 * sc) / 2, sc);

  double tg = since(); T0 = chrono::steady_clock::now(); double t = 0, last = 0, spin = 0, start = -1, winT = -1; float win[4] = {}; bool haveWin = false;
  static bool ready; int frames = 0; static const wl_callback_listener cbL = {[](void *, wl_callback *c, uint32_t) { ready = true; wl_callback_destroy(c); }};
  double total = FLY + SPREAD;
  auto scene = [&](double k) { glUniform1i(U("mode"), 0); glUniform1f(U("scene"), k); glDrawArrays(GL_POINTS, 0, nScene); };
  while (true) {
    t = chrono::duration<double>(chrono::steady_clock::now() - T0).count() / slow; double dt = min(.05, t - last); last = t;
    double fl = start < 0 ? -1 : t - start, rev = fl < 0 ? 0 : clamp01((fl - total) / REVEAL), back = fl < 0 ? 0 : smooth(total, total + BACK, fl);
    if (back >= 1 || (t > 4 && start < 0)) break;
    spin += dt * smooth(0, .7, t) * (1 + .8 * t);
    // regia: posizione, grandezza e fame dei buchi neri
    double B = BOOM[anim], eat = 0, pull = 0, sep = 1e5, bend = 0; float HO[8] = {1382.4f, 848, 1, 1, -9999, 0, 1, 0}; bool gone = fl >= 0;
    if (anim == 0) { eat = pow(clamp01((t - .15) / (B - .4)), 1.5); pull = smooth(B - .55, B - .06, t); HO[2] = 1 - smooth(B - .35, B - .04, t); }
    else if (anim == 1) {
      double x = clamp01(t / (B - .05)), w = smooth(.02, .5, x), a = -.35 + 2 * M_PI * 2.7 * (1 - pow(1 - x, .4)); sep = 1750 * pow(1 - x, .7);
      double dx = cos(a), dy = sin(a) * (.35 + .25 * w), cX = 1382.4 + (1280 - 1382.4) * w, cY = 848 + (800 - 848) * w, sh = 1 - smooth(.94, 1, x);
      HO[0] = cX - dx * sep * .5 * w; HO[1] = cY - dy * sep * .5 * w; HO[2] = (1 - .48 * w) * sh;
      HO[4] = cX + dx * sep * (1 - .5 * w); HO[5] = cY + dy * sep * (1 - .5 * w); HO[6] = .5 * sh; HO[7] = smooth(0, .12, x);
      eat = .97 * pow(smooth(.55, 1.04, x), 1.7); pull = smooth(.84, 1, x); bend = smooth(0, .45, x);
    } else if (anim == 3) {
      double x = clamp01(t / B); HO[2] = 1 + 11 * pow(x, 3.2); eat = .8 * pow(smooth(.3, 1, x), 1.5); bend = smooth(0, .5, x); HO[0] += (1280 - 1382.4) * smooth(0, 1, x); HO[1] += 60 * smooth(.2, 1, x) * HO[2] / 3;
    } else eat = .95 * pow(clamp01((t - .1) / (B + .25)), 1.3);
    if (gone && anim != 2) HO[3] = HO[7] = 0, pull = 1, bend = 0;
    glUniform4fv(U("H"), 2, HO); glUniform4f(U("win"), win[0], win[1], win[2], win[3]); glUniform1f(U("eat"), eat); glUniform1f(U("pull"), pull); glUniform1f(U("sep"), sep); glUniform1f(U("bend"), bend); glUniform1i(U("anim"), anim);
    if (start < 0) {                                     // aspetta la finestra e le posizioni delle scritte
      if (!haveWin && (haveWin = kid && findWin(kid, win))) winT = t;
      FILE *h = haveWin ? fopen(ho.c_str(), "rb") : 0;
      if (h || (haveWin && t - winT > 1.2)) {
        findWin(kid, win); float hd[2], q[4]; vector<V> fly;
        auto add = [&](float x, float y, float k, float delay) { fly.push_back({0, 0, 0, 0, 1.1f + .4f * R(), k, 0, 2, x, y, .08f + delay * SPREAD, R() * 900}); };
        for (int i = 0; i < 9000; i++) fly.push_back({0, 0, 0, 0, 1.f + .7f * R(), .5f + .5f * R(), 0, 3, 0, 0, 0, R() * 900});
        fly.push_back({0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0});
        if (h && fread(hd, 4, 2, h) == 2) {
          float ox = win[0] + (win[2] - hd[0]) / 2, oy = win[1] + (win[3] - hd[1]) / 2;     // kitty centra il testo nella finestra
          while (fread(q, 4, 4, h) == 4) add(ox + q[0], oy + q[1], q[2], q[3] < 0 ? .75f * R() : .15f + .7f * q[3] + .15f * R());
        }
        for (float s = 0, P = 2 * (win[2] + win[3]); s < P; s += 1.6f) {                    // il bordo della finestra
          float a = s, x, y; if (a < win[2]) x = a, y = 0; else if ((a -= win[2]) < win[3]) x = win[2], y = a; else if ((a -= win[3]) < win[2]) x = win[2] - a, y = win[3]; else x = 0, y = win[3] - (a - win[2]);
          add(win[0] + x, win[1] + y, .9f, .6f * R()); fly.back().R = 1; fly.back().f = s;
        }
        if (h) { fclose(h); unlink(ho.c_str()); }
        nFly = fly.size(); pts.insert(pts.end(), fly.begin(), fly.end()); glBufferData(GL_ARRAY_BUFFER, pts.size() * sizeof(V), pts.data(), GL_STATIC_DRAW);
        start = max(t, BOOM[anim]);
      }
    }
    glUniform1f(U("spin"), spin); glUniform1f(U("mixv"), smooth(.1, .8, t)); glUniform1f(U("boom"), fl); glUniform1f(U("dust"), 1 - rev);
    // sotto le finestre: lo sfondo in movimento; alla fine sfuma in quello fermo
    eglMakeCurrent(ed, lo.e, lo.e, cx); glDisable(GL_SCISSOR_TEST); double k = 1 - back;
    glBlendFunc(GL_ONE, GL_ONE); glClearColor(4 / 255. , 4 / 255., 5 / 255., 1); glClear(GL_COLOR_BUFFER_BIT); scene(1);
    if (k < 1) { glBlendEquation(GL_FUNC_ADD); glBlendFunc(GL_ZERO, GL_CONSTANT_ALPHA); glBlendColor(0, 0, 0, k); glEnable(GL_BLEND);
      static GLuint fp = 0; if (!fp) { fp = glCreateProgram(); glAttachShader(fp, sh(GL_VERTEX_SHADER, "#version 300 es\nvoid main(){vec2 p=vec2(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.);gl_Position=vec4(p,0.,1.);}")); glAttachShader(fp, sh(GL_FRAGMENT_SHADER, "#version 300 es\nprecision mediump float;out vec4 o;void main(){o=vec4(0.);}")); glLinkProgram(fp); }
      glUseProgram(fp); glDrawArrays(GL_TRIANGLES, 0, 3); glUseProgram(pr); glBlendEquation(GL_MAX); glBlendFunc(GL_ONE, GL_ONE); }
    eglSwapBuffers(ed, lo.e);
    // sopra a tutto: copre la finestra finche' non e' composta, e i puntini in volo
    eglMakeCurrent(ed, hi.e, hi.e, cx); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
    if (haveWin && rev < 1) {
      float m = 4 * mon.s, c = 1 - rev; glEnable(GL_SCISSOR_TEST); glScissor(win[0] - m, H - (win[1] + win[3] + m), win[2] + 2 * m, win[3] + 2 * m);
      glClearColor(4 / 255. * c, 4 / 255. * c, 5 / 255. * c, c); glClear(GL_COLOR_BUFFER_BIT); double s = 1 - smooth(.25, total - .15, fl); if (s > 0) scene(s); glDisable(GL_SCISSOR_TEST);
    }
    if (nFly) { glUniform1i(U("mode"), 1); glDrawArrays(GL_POINTS, nScene, nFly); }
    ready = false; wl_callback_add_listener(wl_surface_frame(hi.s), &cbL, 0); eglSwapBuffers(ed, hi.e); if (++frames == 2) spawn();
    while (!ready) if (wl_display_dispatch(dpy) < 0) return 0;
  }
  unlink(ho.c_str());
  if (getenv("BH_DEBUG")) fprintf(stderr, "wayland %.3f gl %.3f  fps %.1f  animazione %d  finestra %.2fs  volo %.2fs  fine %.2fs  puntini %zu+%zu\n", tw, tg, frames / t, anim, winT, start, t, nScene, nFly);
}
