// Super+Q: lo sfondo si mette in moto e i suoi puntini costruiscono il terminale.
// Quattro sfondi (BH_THEME=0..3, altrimenti quello scritto da sfondo in $XDG_RUNTIME_DIR/blackhole-theme), quattro animazioni ciascuno.
//   blackhole-open [opzioni per kitty]
// Animazioni a caso e mai due volte la stessa di fila (BH_ANIM=0..3 per sceglierla). Buco nero:
//   0 collasso: il disco viene risucchiato, il buco nero si riduce a un punto ed esplode
//   1 fusione:  arriva un secondo buco nero, si girano attorno risucchiandosi, si fondono ed esplodono
//   2 getti:    il buco nero divora il disco e spara due getti che ricadono a formare il terminale
//   3 caduta:   ci si cade dentro, l'ombra inghiotte lo schermo e i puntini tornano a spirale da fuori
// Morte Nera: 0 superlaser su un pianeta, 1 esplode il reattore, 2 spara contro lo schermo, 3 iperspazio
// Luna:       0 si comprime tra le mani, 1 diventa sabbia, 2 lanciata verso di noi, 3 si srotola in un anello
// Vortice:    0 risucchio, 1 corrente, 2 giroscopio, 3 tornado
// Se l'animazione e' gia' in corso (Super+Q+Q) la interrompe: il terminale appare subito.
// Due superfici: una sopra lo sfondo (sotto le finestre) e una sopra a tutto, trasparente, per i puntini in volo.
// Il terminale vero si apre subito, coperto finche' i puntini non l'hanno composto: se questo programma muore, resta il terminale.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <fcntl.h>
#include <poll.h>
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

const double BOOM[4][4] = {{1.35, 2.7, .95, 1.55}, {2.6, 2.2, 1.75, 1.6}, {1.5, 1.55, 1.7, 2.0}, {1.5, 1.35, 2.1, 2.0}};                    // quando esplode (secondi)
const float FLY = .95, SPREAD = .4, REVEAL = .22, BACK = .5;  // volo dei puntini, scaglionamento, comparsa del terminale, ritorno dello sfondo
// da dove arrivano i puntini in volo: 0 scoppio, 1 getti, 2 spirale da fuori, 3 dritti da fuori, 4 dall'oggetto che esplode, 5 anello, 6 dal basso, 7 correnti orizzontali, 8 tornado
const int STYLE[4][4] = {{0, 0, 1, 2}, {0, 4, 3, 3}, {0, 6, 2, 5}, {0, 7, 0, 8}};
static int theme = 0;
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
static const char *HEAD = R"(#version 300 es
precision highp float; precision highp int;
layout(location=0) in vec4 p; layout(location=1) in vec4 q; layout(location=2) in vec4 g;
uniform vec2 res; uniform vec3 map; uniform vec4 H[2];      // buchi neri: centro, scala, opacita'
uniform vec4 win; uniform float spin, mixv, boom, scene, dust, eat, pull, sep, bend; uniform int mode, anim, style; uniform float T, B; uniform vec2 O;
out float al; out float rad; out float soft; out float tin;
const float INC = 1.413716694, PPM = 40.; const vec2 C = vec2(1382.4, 848.);
float ease(float x) { x = clamp(x, 0., 1.); return x*x*x*(x*(6.*x - 15.) + 10.); }
float ss(float a, float b, float x) { x = clamp((x - a)/(b - a), 0., 1.); return x*x*(3. - 2.*x); }
mat2 rot(float a) { float c = cos(a), s = sin(a); return mat2(c, s, -s, c); }
float h1(float n) { return fract(sin(n*127.1)*43758.5453); }
vec2 disc(float r, float f, float r0, out float lum) {
  float ca = 1. - (1. - sin(INC)*cos(f))*(1. - 2./r), b = r*sqrt(max(0., 1. - ca*ca))/sqrt(1. - 2./r);
  vec2 d = vec2(-sin(f), -cos(f)*cos(INC)), P = b*d/(length(d) + 1e-6);
  float z = (1. + pow(r0, -1.5)*clamp(P.x, -r0, r0)*sin(INC))/sqrt(1. - 3./r0);
  lum = 11.*pow(r0/9., -1.9)*(1. - sqrt(5.6/r0))/pow(z, 4.)*pow(1. - clamp((r0 - 8.)/38., 0., 1.), 1.5);
  return vec2(P.x, -P.y)*PPM;
}
)";
// ---- le scene: ogni sfondo muove i suoi puntini. ty 0: puntino dello sfondo (p = u,v,x,y), ty 1: comparsa (h = quale)
static const char *SCENE[4] = {R"(void scena(int h, int ty, inout vec2 P, inout float size) {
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
    if (anim == 3) size *= min(2.2, pow(max(H[0].z, 1.), .4));
}
)",
R"(const vec2 DS = vec2(1800., 830.), DI = vec2(1635., 630.), PL = vec2(560., 930.);
void scena(int h, int ty, inout vec2 P, inout float size) {
  float x = clamp(T/B, 0., 1.), n = h1(p.z*.37 + p.w*1.7), late = max(boom, 0.); P = p.zw;
  vec2 F = anim == 2 ? mix(DI, vec2(1280., 800.), ss(0., .7, x)) : DI + vec2(-62., 22.);
  float zo = anim == 2 ? 1. + 1.5*ss(0., .8, x) : 1.;
  if (ty == 0) {
    al = q.y; bool st = p.x < .5;
    if (st) { al *= 1. + min(1., T)*.5*sin(T*6.*(.5 + n) + n*40.); P += vec2(-24., 4.)*ss(0., 1., T/2.5)*T; }
    if (anim == 0) {
      float ch = ss(.35, 1.2, T)*(1. - .55*ss(1.2, 1.34, T)*step(T, 1.38)), fire = step(1.38, T), dF = length(p.zw - F);
      if (!st) {                                                            // luce dell'energia sulla corazza, tremito, rinculo
        float lit = exp(-dF/170.)*ch + fire*exp(-dF/(260. + 60.*sin(T*47.)))*(1. - ss(2.45, 2.6, T)); al = min(1., al*(1. - .35*ss(1.0, 1.34, T)*(1. - fire)) + .75*lit*(.4 + .6*n)); tin = clamp(lit*1.3, 0., 1.)*step(.25, n);
        P += vec2(30., -11.)*exp(-5.*max(0., T - 1.38))*fire + vec2(sin(T*91. + n*3.), cos(T*77.))*(1.4*ss(.5, 1.34, T) + 1.6*fire*(1. - late));
      }
      if (p.x > 1.5) al = min(1., al + .55*ch);
    } else if (anim == 1 && !st) {                                          // crepe dal nucleo, implosione, poi va in pezzi
      vec2 d = (p.zw - DS)/500., k0 = p.zw + 26.*sin(p.wz/41.) + 14.*sin(p.wz/17. + 2.), id = floor(k0/88.), c0 = (id + .5)*88.; float hk = h1(id.x*3.1 + id.y*17.7), hj = h1(id.x*7.3 + id.y*5.9);
      float cr = abs(sin(d.x*7. + 3.*sin(d.y*5.)) + sin(d.y*9. + 2.*sin(d.x*6.))), go = ss(.10, .85, x)*1.6 - length(d - vec2(.1, -.05));
      float hot = ss(.26, .0, cr)*ss(0., .12, go), co = exp(-dot(d, d)*7.)*ss(.45, 1., x), im = ss(.84, 1., x), pul = .65 + .35*sin(T*(20. + 30.*x) - length(d)*9.);
      al = max(al*(1. - .35*x), max(hot*pul, co*(.5 + .5*n))); tin = max(hot*(1. - im), co*.5*(1. - im)); size *= 1. + .7*hot + .4*co;
      P = DS + (p.zw - DS)*(1. + .02*ss(.3, .8, x) - .20*im*im) + vec2(sin(T*83.), cos(T*71.))*(2.*x + 9.*x*x*x);
      if (boom >= 0.) {                                                     // ogni pezzo vola via girando, i bordi ancora incandescenti
        float e = 1. - exp(-1.9*boom), far = length(c0 - DS)/500., rim = max(abs(fract(k0.x/88.) - .5), abs(fract(k0.y/88.) - .5))*2.; vec2 dir = normalize(c0 - DS + (vec2(hk, hj) - .5)*260. + .01);
        P = DS + (c0 - DS)*.80 + dir*(520. + 1050.*hk + 500.*far)*e + rot((hj - .5)*13.*e)*(p.zw - c0)*(1. - .25*e) + (vec2(n, h1(n*91.)) - .5)*70.*e*e;
        al = min(1., q.y*1.2 + .9*ss(.55, 1., rim)*exp(-3.*boom))*exp(-1.7*boom)*step(.12, n + .5*exp(-4.*boom)); tin = ss(.5, 1., rim)*exp(-2.2*boom); size = q.x*1.15;
      }
    } else if (anim == 2) {
      float w = st ? .25 : 1.; P = mix(P, F + (P - DI)*zo, w); size *= mix(1., min(1.6, zo), w); if (p.x > 1.5) al = min(1., al + ss(.2, .8, x));
      P += vec2(sin(T*97. + n), cos(T*81.))*5.*ss(.5, .9, x);
    } else if (anim == 3) {
      vec2 c = vec2(1280., 800.); float k = ss(.50, .97, x);
      if (st) { P = c + (P - c)*(1. + 5.*pow(x, 4.)); al *= 1. - ss(.5, .7, x); }
      else { P = mix(P, c + (p.zw - DS)*.012, k*k*k); P += (P - c)*.10*sin(k*3.14); al *= 1. - ss(.92, 1., k); size *= 1. - .4*k; }
    }
    if (boom > 0. && anim != 1) {                                           // l'onda d'urto porta via tutto
      vec2 d = P - O; float l = length(d) + 1., w = max(0., boom*2600. - l*.8); P += d/l*w*(.5 + n); al *= exp(-w/420.);
    }
  } else if (h == 0) {                                                      // il pianeta: si scalda dal punto colpito, si crepa, si gonfia, esplode a pezzi
    float s = sqrt(p.x), a = p.y, r = 150.; vec2 d = s*vec2(cos(a), sin(a)), I = normalize(F - PL)*.86; float z = sqrt(max(0., 1. - s*s));
    float lon = atan(d.x, z) + min(T, 2.6)*.35, land = ss(-.1, .25, sin(lon*3. + 2.*sin(d.y*4.))*cos(d.y*3.7 + sin(lon*2.)));
    float hit = ss(1.50, 2.55, T), heat = ss(.30, -.05, length(d - I) - 2.1*hit)*step(1.50, T), cr = ss(.30, .02, abs(sin(d.x*8. + 3.*sin(d.y*6.)) + sin(d.y*10. + 2.*sin(d.x*7.))))*ss(-.2, .2, 2.6*hit - length(d - I));
    float sq = 1. + .022*hit*sin(T*63. + a*3.)*hit + .10*hit - .30*ss(2.48, 2.6, T);
    P = PL + d*r*sq + vec2(sin(T*91.), cos(T*77.))*8.*hit*hit;
    al = ss(.05, .5, T)*((.12 + .75*land)*max(.08, dot(vec3(d.x, -d.y, z), normalize(vec3(.6, .5, .62))))*(1. - .4*hit)) + max(heat*(.22 + .78*land)*(.4 + .6*p.z)*(.45 + .55*z), cr); tin = clamp(max(cr, heat*(1.1 - .9*ss(.5, .0, length(d - I)))), 0., 1.); size *= 1. + .4*heat;
    if (boom >= 0.) {
      vec2 k0 = d*3.2 + .5*sin(d.yx*6.), id = floor(k0), c0 = (id + .5)/3.2; float hk = h1(id.x*3.1 + id.y*17.7 + 4.), e = 1. - exp(-2.4*boom), tail = p.z*p.z;
      P = PL + c0*r + normalize(c0 + (vec2(hk, h1(hk*53.)) - .5)*.8 - I*.35)*(260. + 1150.*hk)*e*(1. - .45*tail) + rot((hk - .5)*12.*e)*(d - c0)*r*(1. - .3*e) + (vec2(p.w, h1(p.w*77.)) - .5)*90.*e;
      al = (.95 - .6*tail)*exp(-2.3*boom); tin = tail*.9*exp(-1.2*boom); size = q.x*1.2;
    }
  } else if (h == 1) {                                                      // gli otto raggi che si uniscono
    float i = floor(p.x*8.), a = i*.7854 + .3, s = p.y; vec2 rim = (anim == 2 ? F : DI) + vec2(cos(a), sin(a)*1.0)*128.*zo; vec2 A = anim == 2 ? F : F;
    float on = anim == 0 ? ss(.40 + i*.07, .62 + i*.07, T) : ss(.25 + i*.03, .5 + i*.03, x), off = anim == 0 ? 1. - ss(2.45, 2.6, T) : 1.;
    if ((anim == 0 || anim == 2) && boom < 0.) { P = mix(rim, A, s) + (p.zw - .5)*4.*zo; float pk = pow(.5 + .5*sin(s*13. - T*26.), 4.); al = step(s, on)*on*off*(.35 + .65*pk); size *= 1. + .8*pk; tin = 1. - .7*pk*step(1.1, T); }
  } else if (h == 2) {                                                      // il raggio
    if (anim == 0 && T > 1.38 && boom < .12) {                              // nucleo bianco, due eliche lilla attorno, scintille
      vec2 I = PL + normalize(F - PL)*132., d = I - F, u = normalize(d), v = vec2(-u.y, u.x); float L = length(d), on = pow(ss(1.38, 1.52, T), .8), pw = (.75 + .5*ss(1.5, 2.55, T))*(1. + .16*sin(T*70.))*(1. - ss(2.52, 2.62, T)), g = p.z + p.w - 1., s = fract(p.x + T*3.1), off;
      float fan = ss(0., .10, s);                                           // esce stretto dal punto dove si uniscono i raggi
      if (p.y < .5) { off = g*13.*pw*(.35 + .65*fan); al = 1.; tin = ss(.35, .9, abs(g))*.7; size *= 1.35; }
      else if (p.y < .78) { float k = p.y < .64 ? 0. : 3.1416, w = s*L/46. - T*34. + k; off = sin(w)*21.*pw*fan + g*3.; al = .35 + .6*(.5 + .5*cos(w)); tin = 1.; size *= 1. + .25*cos(w); }
      else { float ag = fract(T*2.6 + p.w), sg = p.z < .5 ? -1. : 1.; off = sg*(8. + ag*(30. + 110.*h1(p.z*91.)))*pw; s = clamp(s - ag*.05, 0., 1.); al = (1. - ag)*.8; tin = step(.4, p.z); size *= .85; }
      P = F + d*s + v*off + v*sin(T*60.)*1.5; al *= step(s, on);
    } else if (anim == 2 && boom < .25) {                                   // verso di noi: riempie lo schermo
      float on = ss(.70, 1., x), a = p.y*6.2831853, s = fract(p.x + T*3.); float r = (20. + 2100.*pow(s, 1.6))*on; P = F + vec2(cos(a), sin(a))*r; al = step(.70, x)*(1. - s*.35)*(1. - ss(0., .25, boom)); tin = ss(0., .5, s); size *= 1. + 1.6*s;
    }
  } else if (h == 3) {                                                      // bagliore, scintille
    float a = p.y*6.2831853, r = sqrt(p.x);
    if (anim == 0 && boom < 0.) {                                           // energia risucchiata nel punto focale, poi la vampata
      float c = ss(.45, 1.3, T), pre = 1. - .6*ss(1.2, 1.36, T)*step(T, 1.38), fi = step(1.38, T), fl = fi*exp(-6.*(T - 1.38));
      if (p.z < .45) { P = F + vec2(cos(a), sin(a))*r*r*(20. + 30.*c*pre + 26.*fi + 210.*fl)*(1. + .15*sin(T*60.)); al = max(c, fl)*(1.08 - r)*(1. - ss(2.5, 2.6, T)); tin = r*(1. - fl); size *= 1. + .5*fl; }
      else { float ag = fract(T*1.15 + p.x), R = pow(1. - ag, 1.5)*(120. + 330.*p.w), w = a + ag*ag*5.; P = F + vec2(cos(w), sin(w)*.9)*R; al = ss(.3, .7, T)*(1. - ss(1.15, 1.34, T))*ag*(1. - ss(.92, 1., ag))*.95; tin = step(.35, p.w); }
    }
    else if (anim == 2 && boom < 0.) { float c = ss(.35, .75, x); P = F + vec2(cos(a), sin(a))*r*r*(30. + 90.*c); al = c*(1.1 - r); tin = r; }
    else if (anim == 1 && boom < 0.) {                                      // esplosioni a catena lungo la trincea, poi ovunque
      float i = floor(p.z*20.), t0 = i < 9. ? .10 + .045*i : .46 + .042*(i - 9.), e = (x - t0)/(.17 + .08*h1(i + 9.)), big = 120. + 130.*h1(i + 3.);
      vec2 c = i < 9. ? DS + vec2(420. - 92.*i, 14. + 10.*sin(i*2.)) : DS + rot(i*2.4)*vec2(110. + 300.*h1(i + 5.), 0.);
      if (e > 0. && e < 1.) { float g = 1. - pow(1. - e, 3.), f = h1(p.w*91.7 + p.y*3.), lob = 1. + .13*sin(a*4. + i*3.) + .10*sin(a*7. - i*5.) + .08*sin(a*13. + i); bool sp = p.w < .22;   // palla di fuoco piena e sfumata, piu' le schegge
        P = c + vec2(cos(a), sin(a))*big*g*(sp ? .7 + 1.7*f*f : (r*.65 + f*.35)*lob) + vec2(0., -18.*e); al = pow(1. - e, sp ? 1.1 : 1.7)*(sp ? .8 : 1.15 - .6*r); tin = sp ? .8 : ss(.1, .8, e + r*.35 - .2); size *= sp ? 1. : 1.5; }
    }
  } else if (h == 5) {
    if (anim == 0) {                                                        // schizzi dal punto colpito, anello alla bocca del raggio
      vec2 I = PL + normalize(F - PL)*132., u = normalize(F - PL), v = vec2(-u.y, u.x); float a = p.y*6.2831853;
      if (p.w < .22) { float e = (T - 1.38)/.55; if (e > 0. && e < 1.) { float R = 30. + 330.*(1. - pow(1. - e, 2.5)); P = F - u*70.*e + v*cos(a)*R + u*sin(a)*R*.28 + (p.zw - .5)*6.; al = pow(1. - e, 1.6); tin = .7; } }
      else if (T > 1.5 && boom < .1) { float ag = fract(T*1.9 + p.x), sp = (p.z + h1(p.z*71.3) - 1.)*1.8; vec2 d = u*cos(sp) + v*sin(sp); P = I + d*(6. + ag*(90. + 330.*p.w*p.w)*(.6 + .6*ss(1.5, 2.5, T))) + v*sin(a)*5.; al = pow(1. - ag, 1.3)*ss(1.5, 1.6, T); tin = ss(.1, .6, ag); size *= 1.3 - .5*ag; }
    } else if (anim == 1 && boom < .3) {                                    // lame di luce che escono dalle crepe
      float i = floor(p.z*15.), a = i*2.39996 + .25*sin(T*1.4 + i), t0 = .42 + .032*i, on = ss(t0, t0 + .16, x), s = p.x, wd = (.012 + .035*h1(i + 2.))*(1. + .4*sin(T*31. + i*5.)); float lg = (330. + 1250.*h1(i + 6.))*on*(1. + 1.2*max(boom, 0.));
      a += (p.y - .5 + (p.w - .5))*wd; P = DS*1. + vec2(cos(a), sin(a))*(40. + (400. + lg)*s); al = min(1., 1.5*on*pow(1. - s, .9)*(.45 + .55*p.w))*exp(-9.*max(boom, 0.))*step(0., x - t0); tin = .35 + .6*s;
    }
  } else if (h == 4 && anim == 3) {                                         // stelle che si allungano
    vec2 c = vec2(1280., 800.), d = normalize(p.zw - c); float lag = p.x, k = pow(x, 2.2), l = log(length(p.zw - c)/18.), sp = .6 + .6*p.y;   // chi esce dallo schermo rinasce al centro
    float r = 18.*exp(mod(l + 7.*k*sp, 4.6) - lag*.55*ss(.08, .7, x)); P = c + d*r*(1. + max(boom, 0.)*3.);
    al = ss(.0, .25, x)*(1. - .75*lag)*(.4 + .6*p.y)*ss(18., 90., r)*(boom > 0. ? exp(-boom*5.) : 1.); size *= 1. + .5*r/1400.; tin = lag*.7;
  }
}
)",
R"(const vec2 MO = vec2(1052., 769.); const float MR = 295.;
void scena(int h, int ty, inout vec2 P, inout float size) {
  if (ty > 0) return;
  float x = clamp(T/B, 0., 1.), n = h1(p.z*.37 + p.w*1.7), n2 = h1(p.z*1.3 + p.w*.71); P = p.zw; al = q.y;
  bool moon = p.x > .5 && p.x < 1.5, die = p.x < -.05; float W = moon ? 0. : ss(.03, .34, (die ? -p.x - .1 : p.x > 1.5 ? p.x - 2. : p.x)/.4), side = p.y*2. - 1.; vec2 d = P - MO; float l = length(d) + 1.;
  float br = ss(0., .6, T), mr = MR, seen = 1.; vec2 mc = MO; bool hand = p.x > 1.5;             // W: quanto segue la mano. mc, mr: dov'e' la luna adesso
  float glue = exp(-max(0., l - MR)/170.);                                  // l'alone resta attaccato alla luna
  if (!moon) al *= 1. + .4*br*(1. - W)*sin(T*5.*(.5 + n) + n*40.);
  if (anim == 0) {                                                          // compressa fino a un punto; polvere e luce la seguono
    float k = pow(x, 1.7), sh = 1. - .985*ss(0., 1., k); mr = MR*sh;
    if (moon) { P = MO + rot(k*5.)*d*sh; al = min(1., al*(1. + 2.5*k)); size *= 1. - .25*k; tin = k*.8; }
    else {
      float f = clamp(k*1.7 - l/1500., 0., 1.); vec2 A = MO + rot(mix(f*2., k*2.5, glue))*d*mix(1. - f*f, sh, glue), Hn = P + vec2(-side*46., -22.)*ss(.05, .9, x) + vec2(sin(T*70.), cos(T*63.))*3.*k - d/l*n*n*170.*ss(.1, .9, x)*ss(1.3, 1., l/MR); P = mix(A, Hn, W);
      float lum = exp(-length(P - MO)/(150. + 90.*k))*k; al = min(1., al*(1. - (1. - W)*ss(.8, 1., f)) + .35*lum); tin = lum*.6; }
    if (moon && boom >= 0.) al = 0.;
  } else if (anim == 1) {                                                   // sabbia: cola tra le dita, dal basso verso l'alto
    float t0 = .10 + (1. - (d.y/MR*.5 + .5))*.62 + .16*n, e = max(0., T - t0);
    if (moon) { float g = e*e*1500.; P += vec2((n - .5)*90.*e + sin(e*9. + n*30.)*10.*min(1., e*3.) - d.x*.35*min(1., e*1.6), g); float fl = 1540. + 46.*n2 - 90.*exp(-pow((P.x - MO.x)/260., 2.))*ss(.4, 1.5, T); if (P.y > fl) { P.y = fl; P.x += (n2 - .5)*560.*min(1., (g - (fl - p.w))/500.); } al = min(1., al*1.15); }
    else P += vec2(side*8., 5.)*ss(.2, 1., x)*W;
    if (die) seen = ss(t0 + .10, t0 + .55, T);
  } else if (anim == 2) {                                                   // lancio: la mano scende, lei ci viene addosso
    float up = sin(min(1., x/.42)*1.5708), z = ss(.38, 1., x), s = 1. + 9.*z*z*z; vec2 c = mix(MO - vec2(0., 330.*up), vec2(1280., 800.), z); mc = c; mr = MR*s;
    if (moon) { P = c + rot(x*1.4*ss(0., .3, x))*d*s; size *= min(5., pow(s, .72)); }
    else {
      vec2 A = vec2(1280., 800.) + (P - vec2(1280., 800.))*(1. + .6*z*z) + vec2(0., -120.*up)*exp(-l/500.), Hn = P - d/l*n*n*150.*ss(.05, .5, x)*ss(1.3, 1., l/MR) + vec2(side*40.*x, -50.*sin(min(1., x/.3)*3.1416) + 1300.*pow(max(0., x - .25), 1.6)); P = mix(mix(A, c + d*s, glue), Hn, W);   // la polvere sale con lei
      al *= 1. - (1. - W)*ss(.18, .62, x)*exp(-l/1100.); al *= mix(1., ss(.985, 1.03, length(P - c)/mr), max(ss(0., .12, z), (1. - W)*ss(0., .04, x))); }   // la luna copre quello che ha dietro
  } else {                                                                  // si srotola e diventa un anello
    float t0 = .12 + .5*(d.x/MR*.5 + .5) + .1*n, e = ss(t0, t0 + .75, T);
    if (moon) {
      float r = 470. + 430.*n2*n2, a = atan(d.y, d.x) + 5.*T*T*.55*(700./r) + n*6.2831853*e; vec2 R = rot(-.32)*vec2(cos(a)*r, sin(a)*r*.30);
      P = mix(MO + rot(T*T*.8)*d, MO + R, e); al = mix(al, .35 + .65*(sin(a)*.5 + .5), e); tin = e*step(.86, n);
      if (e > .6 && sin(a) < 0. && length(P - MO) < 40.) al = 0.;
    } else { P = mix(MO + rot(.25*x*x*(600./(l + 200.)))*d, P + vec2(side*60., 60.)*x*x, W); al *= 1. - .55*x*W; if (die) seen = ss(t0 + .1, t0 + .6, T); }
  }
  if (!moon && (anim == 0 || anim == 2)) al *= 1. - min(1., 5.*W*(1. - W))*ss(.04, .3, x);   // chi sta a meta' tra mano e luce si spegne, invece di tirarsi in un filo
  if (die) { float e = length(P - mc)/mr; al *= anim == 0 || anim == 2 ? ss(.98, 1.22, e)*mix(.22, ss(.35, .95, l/MR), W) : seen*mix(.10, ss(.55, 1., l/MR)*.8, W); if (anim == 2 && x > .40) al *= 1. - ss(.40, .62, x)*(1. - W); }
  if (moon && p.x > .95 && T < 1.2 && (anim == 0 || (anim == 2 && x < .5))) { vec2 e = (P - MO)/MR; float f = -e.y + .42 + .70*(e.x + 1.07); al *= p.x > 1.2 ? ss(-.03, .05, f) : ss(-.12, -.04, f); }   // le dita restano davanti alla luna
  else if (p.x > 1.2 && moon) al *= anim == 0 || anim == 2 ? 1. : ss(.1, .5, T);
  if (boom > 0.) {
    if (moon && anim > 1) { al = 0.; if (anim == 2) { P = O + (P - O)*(1. + 2.*boom); al = q.y*exp(-boom*7.); } }
    else if (!(moon && anim == 1)) { vec2 e = P - O; float m = length(e) + 1., w = max(0., boom*2300. - m*.7); if (anim == 1) w *= .15; P += e/m*w*(.5 + n); al *= exp(-w/420.)*(anim == 1 ? exp(-boom*3.) : 1.); }
    else al *= exp(-max(0., boom - n*.5)*9.);
  }
}
)",
R"(const vec2 VC = vec2(1280., 800.);
// p = raggio, angolo, quanti trattini uguali sull'orbita, posizione lungo il trattino; q.x grandezza, q.y luce, g.x sorte, g.y scarto verticale
void scena(int h, int ty, inout vec2 P, inout float size) {
  float x = clamp(T/B, 0., 1.), n = g.x, late = max(boom, 0.), lag = p.w, spd = 6.2831853/p.z/4.;
  float ph = p.y + spd*T + spd*ss(0., 1., x)*T*T*(anim == 1 ? .6 : 2.2), a = ph - lag*46./p.x*(1. + 1.2*x);
  vec2 E = rot(-.21)*vec2(cos(a)*p.x, sin(a)*p.x*.40 + g.y); float lum = .10 + .90*pow(.5 + .5*sin(a + .55), 1.5); P = VC + E; al = q.y*lum;
  if (anim == 0) {
    float k = clamp(pow(x, 1.5)*1.45 - n*.45, 0., 1.); P = VC + rot(k*k*5.)*E*(1. - k*k*.995); al = min(1., al + k*.8)*(1. - ss(.9, 1., k)*step(x, .95)); tin = k*.8;
    if (boom >= 0.) al = 0.;
  } else if (anim == 1) {                                                   // il vortice si distende in correnti
    float e = ss(.08 + .3*n, .6 + .3*n, x), row = (h1(n*91.3) *1.1 - .05)*1600., v = 900. + 1500.*h1(n*37.1); vec2 S = vec2(mod(P.x + n*900. + v*T*T*.8, 3000.) - 220. - lag*(46. + 170.*e), row + sin(T*3. + n*20. + lag*.6)*6.);
    P = mix(P, S, e); al = mix(al, q.y*(.6 + .6*h1(n*17.)), e)*(1. - .4*lag*e); tin = e*step(.85, n);
    if (boom > 0.) { P.x += boom*2400.; al *= exp(-boom*3.5); }
  } else if (anim == 2) {                                                   // tre anelli su tre assi, come un giroscopio
    float i = floor(n*3.), e = ss(.05, .45, x), R = 330. + 150.*i + (p.x - 700.)*.06, c = ss(.80, 1., x); a = p.y + (2.6 + i)*T*(i == 1. ? -1. : 1.) - lag*36./R;
    vec3 v = vec3(cos(a), sin(a), g.y/500.)*R; float w1 = 1.1 + T*(1.7 + .6*i) + i*2.1, w2 = .5 + T*(1.2 - .5*i) + i; v.yz = rot(w1)*v.yz; v.xz = rot(w2)*v.xz; float pz = v.z/R;
    vec2 S = VC + v.xy*(1200./(1200. - v.z*.5))*(1. - c*c*.99); P = mix(P, S, e); al = mix(al, q.y*(.42 + .5*pz), e); size *= 1. + .3*pz*e; tin = e*(i == 1. ? 1. : 0.); if (boom >= 0.) al = 0.;
  } else {                                                                  // tornado
    float e = ss(.05 + .25*n, .55 + .25*n, x), hh = pow(h1(n*53.7), .8), r = 26. + 620.*pow(hh, 1.7) + 60.*(p.x/900. - .7); a = p.y + (5. + 9.*(1. - hh))*T - lag*42./(r + 60.);
    vec2 c = VC + vec2(150.*sin(T*1.8 + hh*2.6)*(1. - .5*hh), 690. - 1390.*hh); vec2 S = c + vec2(cos(a)*r, sin(a)*r*.24); P = mix(P, S, e); al = mix(al, q.y*(.30 + .7*(sin(a)*.5 + .5)), e); tin = e*step(.88, n);
    if (boom > 0.) { P += normalize(P - vec2(c.x, P.y - 1.))*vec2(1500., 200.)*boom; al *= exp(-boom*5.); }
  }
}
)"};
static const char *FLYS = R"(void main() {
  vec2 P = vec2(0.); al = 0.; soft = 0.; tin = 0.; float size = q.x; int h = int(q.z + .5), ty = int(q.w + .5);
  if (ty < 2) { scena(h, ty, P, size); al *= scene; }
  else {
    float a = 6.2831853*h1(g.w), b = h1(g.w + 7.3), x = boom; vec2 dir = vec2(cos(a), sin(a));
    if (style == 1) {                                         // getti: verso l'alto e il basso, per un po' di tempo
      x -= h1(g.w + 3.1)*.45; float sg = h1(g.w + 5.7) < .5 ? -1. : 1.;
      dir = vec2((h1(g.w + 9.9) - .5)*.34 + .07*sin(b*20. + boom*9.), sg);
    }
    if (ty == 4) { P = O; soft = 1.; size = style == 4 ? 900. : 520.; al = style == 1 ? .5*exp(-5.*max(boom, 0.)) : .95*exp(-8.*max(boom, 0.)); if (boom < 0. || style == 7 || style == 6) al = 0.; }
    else if (x > 0.) {
      float go = 1. - exp(-4.2*x);
      if (ty == 3) {                                         // detriti: un terzo forma l'onda d'urto
        float sp = style == 2 ? 200. + 2600.*b : style == 1 ? 300. + 1100.*b : (b < .33 ? 1500. + 40.*h1(g.w + 2.) : 250. + 1700.*b*b);
        if (style == 7) { P = vec2(-1500.*(b + h1(g.w + 5.1)) - 60. + 4600.*boom, 1600.*h1(g.w + 2.)); al = q.y*.8*exp(-1.6*x)*dust; } else {
        vec2 dd = dir; if (style == 4 && b < .45) dd = rot(-.12)*vec2(dir.x, dir.y*.16)*1.25, sp = 1500. + 60.*h1(g.w + 2.); if (style == 6) dd.y = -abs(dd.y)*.6, sp *= .5;
        P = O + (style == 6 ? vec2(0., 780.) : vec2(0.)) + dd*sp*go; al = q.y*exp(-2.6*x)*dust; tin = b < .33 ? .6 : 0.; }
      } else {
        P = O + dir*(style == 1 ? 250. + 750.*b : 160. + 900.*sqrt(b))*go;
        float e = ease((boom - g.z)/0.95); vec2 G = g.xy;
        if (p.x > 0.) {                                      // cornice: i puntini scorrono lungo il bordo
          float s = mod(p.y + boom*(260. + 240.*h1(g.w + 4.4)), 2.*(win.z + win.w)); vec2 j = (vec2(h1(g.w + 1.7), h1(g.w + 2.9)) - .5)*3.;
          G = win.xy + j + (s < win.z ? vec2(s, 0.) : s < win.z + win.w ? vec2(win.z, s - win.z) : s < 2.*win.z + win.w ? vec2(2.*win.z + win.w - s, win.w) : vec2(0., 2.*(win.z + win.w) - s));
        }
        if (style == 2) { float w = a - 1.6*boom; P = O + vec2(cos(w), sin(w))*(1750. + 500.*b)*(1. - .25*go); }
        float cv = .22, dl = b*6.28;
        if (style == 3) P = O + dir*(1750. + 500.*b)*(1. - .3*go), cv = .04;
        else if (style == 4) { vec2 d0 = p.zw - O; P = p.zw + d0/(length(d0) + 40.)*(260. + 620.*b)*go; al = 1.; }
        else if (style == 5) { float r = 470. + 430.*b*b, w = a + 9.*boom*(700./r); P = O + rot(-.32)*(vec2(cos(w), sin(w)*.30)*r*(1. + .35*go)); }
        else if (style == 6) { float w = b + h1(g.w + 2.2) + h1(g.w + 3.3) - 1.5; P = vec2(O.x + w*620.*(1. + go*1.1), 1560. - 30.*h1(g.w + 1.) - go*1500.*pow(h1(g.w + 6.), 1.3)*exp(-w*w*1.2)); cv = .12; }
        else if (style == 7) { P = vec2(G.x, G.y); P = (P - map.xy)/map.z - vec2(2700. + 900.*b, 0.); cv = 0.; }
        else if (style == 8) { float hh = pow(b, .8), r = (26. + 620.*pow(hh, 1.7))*(1. + 1.1*go), w = a + (5. + 9.*(1. - hh))*(B + boom); P = O + vec2(150.*sin(B*1.8 + hh*2.6) + cos(w)*r, 690. - 1390.*hh + sin(w)*r*.24); }
        vec2 Q = (G - map.xy)/map.z, d = Q - P;
        P += d*e + vec2(-d.y, d.x)*cv*sin(3.14159265*e);     // curva arrivando
        float a0 = style == 7 ? step(.001, e) : 1.; al = mix(1., q.y, e)*dust*a0; size = mix(size*1.2, 1.05/map.z, e); if (style != 1) tin = (1. - e)*step(.8, h1(g.w + 8.8));
      }
    }
  }
  if ((mode == 1) != (ty > 1) || al < .004) { gl_Position = vec4(9.); gl_PointSize = 1.; return; }
  P = P*map.z + map.xy; rad = size*map.z; gl_PointSize = 2.*rad + 3.; gl_Position = vec4(P.x/res.x*2. - 1., 1. - P.y/res.y*2., 0., 1.);
})";
static const char *FS = R"(#version 300 es
precision highp float; precision highp int; in float al; in float rad; in float soft; in float tin; out vec4 o; const vec3 B = vec3(4., 4., 5.)/255.;
uniform int mode;
void main() {
  float k = al*clamp(rad + .5 - length(gl_PointCoord - .5)*(2.*rad + 3.), 0., 1.); if (soft > .5) k = al*pow(max(0., 1. - 2.*length(gl_PointCoord - .5)), 3.); if (k < .003) discard;
  vec3 C = mix(vec3(242., 239., 232.), vec3(169., 156., 255.), clamp(tin, 0., 1.))/255.;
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

static int lockFd = -1; static char **selfArgs;
static void nomem(const char *why) {                     // memoria video finita (per esempio con un modello di IA caricato): riprova con il processore a mezza risoluzione, poi rinuncia e apre il terminale
  if (getenv("BH_DEBUG")) fprintf(stderr, "blackhole-open: %s\n", why);
  if (!kid && !getenv("BH_HALF")) { setenv("BH_HALF", "1", 1); setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1); setenv("__EGL_VENDOR_LIBRARY_FILENAMES", "/usr/share/glvnd/egl_vendor.d/50_mesa.json", 1); unsetenv("BH_HANDOFF"); close(lockFd); execv("/proc/self/exe", selfArgs); }
  spawn(); if (hoPath) unlink(hoPath); _exit(0);
}
// dispatch con un limite di tempo: se il compositore non risponde non resta appeso
static bool waitWl(wl_display *d, int ms) {
  while (wl_display_prepare_read(d)) if (wl_display_dispatch_pending(d) < 0) return false; else return true;
  wl_display_flush(d); pollfd p{wl_display_get_fd(d), POLLIN, 0}; int k; while ((k = poll(&p, 1, ms)) < 0 && errno == EINTR);
  if (k <= 0) { wl_display_cancel_read(d); return false; } return wl_display_read_events(d) == 0 && wl_display_dispatch_pending(d) >= 0;
}

int main(int argc, char **argv) {
  selfArgs = argv;
  string run = getenv("XDG_RUNTIME_DIR") ? getenv("XDG_RUNTIME_DIR") : "/tmp", home = getenv("HOME") ? getenv("HOME") : "";
  if (const char *r = getenv("BH_RUN")) run = r;           // cartella diversa per le prove, cosi' non disturbano il Super+Q vero
  int lk = open((run + "/blackhole-open.lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
  if (flock(lk, LOCK_EX | LOCK_NB)) {                    // gia' in corso: salta l'animazione, non aprire un altro terminale
    char b[32] = {}; for (int i = 0; i < 50 && pread(lk, b, 31, 0) <= 0; i++) usleep(2000);
    int p = atoi(b); if (p > 1) kill(p, SIGTERM); return 0;
  }
  lockFd = lk; const char *sl = getenv("BH_SLOW"); double slow = sl ? max(1., atof(sl)) : 1;    // rallentatore, per registrare le demo
  // BH_FILM=file di blackhole-term: niente schermo, disegna i fotogrammi (RGB 2560x1600 a 60 al secondo, su stdout) per le demo. BH_WALL: sfondo in PPM
  const char *film = getenv("BH_FILM"); const float FW[4] = {16, 64, 2528, 1520}; if (film) kid = -1;
  if (ftruncate(lk, 0)) {} dprintf(lk, "%d\n", getpid()); alarm(film ? 0 : 7 * slow);
  int anim = -1; { string lp = run + "/blackhole-last"; FILE *l = fopen(lp.c_str(), "r"); int old = -1; if (l) { if (fscanf(l, "%d", &old) != 1) old = -1; fclose(l); }
    random_device rd; if (const char *a = getenv("BH_ANIM")) anim = clamp(atoi(a), 0, 3); else if (old < 0 || old > 3) anim = rd() % 4; else anim = (old + 1 + rd() % 3) % 4;
    if ((l = fopen(lp.c_str(), "w"))) { fprintf(l, "%d\n", anim); fclose(l); } }
  { const char *e = getenv("BH_THEME"); FILE *l = e ? 0 : fopen((run + "/blackhole-theme").c_str(), "r"); if (e) theme = atoi(e); else if (l) { if (fscanf(l, "%d", &theme) != 1) theme = 0; fclose(l); } theme = clamp(theme, 0, 3); }
  string ho = run + "/blackhole-" + to_string(getpid()) + ".bin";
  // il terminale parte quando lo sfondo in movimento e' pronto; se qualcosa va storto (o si preme di nuovo Q) parte comunque
  if (film) ho = string(film) + ".ho";
  setenv("BH_HANDOFF", ho.c_str(), 1); setenv("BH_SCENE", to_string(theme ? anim : anim == 3 ? 2 : anim == 2 ? 3 : anim).c_str(), 1); setenv("BH_THEME", to_string(theme).c_str(), 1); vector<char *> args = {(char *)"kitty"}; for (int i = 1; i < argc; i++) args.push_back(argv[i]); args.push_back(0);
  kargs = args.data(); hoPath = ho.c_str(); atexit(spawn); signal(SIGTERM, [](int) { spawn(); unlink(hoPath); _exit(0); }); signal(SIGALRM, [](int) { spawn(); unlink(hoPath); _exit(0); });
  auto T0 = chrono::steady_clock::now(); auto since = [&] { return chrono::duration<double>(chrono::steady_clock::now() - T0).count(); };
  // puntini dello sfondo + disco in moto
  vector<V> pts; FILE *f = fopen((home + "/.local/share/blackhole/" + (const char *[]){"dots", "morte-nera", "luna", "vortice"}[theme] + ".bin").c_str(), "rb"); if (film) mon = {"film", 0, 0, 2560, 1600, 1.6}; if (!f || (!film && !findMon(getenv("BH_OUTPUT")))) return 0;
  const float hs = getenv("BH_HALF") ? .5f : 1; mon.w *= hs; mon.h *= hs; mon.s *= hs;   // la superficie resta grande uguale, i pixel sono la meta'
  float d[6]; mt19937 g(5); auto R = [&] { return uniform_real_distribution<float>(0, 1)(g); };
  auto disc = [](double r, double a, double &X, double &Y) {
    const double I = 1.413716694; double ca = 1 - (1 - sin(I) * cos(a)) * (1 - 2 / r), b = r * sqrt(max(0., 1 - ca * ca)) / sqrt(1 - 2 / r), x = -sin(a), y = -cos(a) * cos(I), n = hypot(x, y) + 1e-6;
    X = 1382.4 + b * x / n * 40; Y = 848 - b * y / n * 40;
  };
  vector<pair<float, float>> body;                       // i punti dell'oggetto che esplode
  if (theme == 3) { float e[8]; while (fread(e, 4, 8, f) == 8) pts.push_back({e[0], e[1], e[2], e[3], e[4], e[5], 0, 0, e[6], e[7], 0, 0}); }
  else if (theme) while (fread(d, 4, 6, f) == 6) { pts.push_back({d[4], d[5], d[0], d[1], d[2], d[3], 0, 0, 0, 0, 0, 0}); if (d[4] > 0) body.push_back({d[0], d[1]}); }
  else while (fread(d, 4, 6, f) == 6) {
    V v{d[4], d[5], d[0], d[1], d[2], d[3], 0, 0, 0, 0, 0, 0};
    if (d[4] > 0) { double X, Y; disc(d[4], d[5], X, Y); v.x = d[0] - X; v.y = d[1] - Y; }   // parte esattamente dov'e' nello sfondo
    else if (hypot(d[0] - 1382.4, d[1] - 848) < 262 && d[1] < 885) { v.R = -1; v.x = d[0] - 1382.4; v.y = d[1] - 848; }   // anello di luce
    pts.push_back(v);
  }
  fclose(f);
  if (!theme) for (int i = 0; i < (anim == 1 ? 130000 : 90000); i++) pts.push_back({6 + 40 * powf(R(), 1.25f), 6.2831853f * R(), 0, 0, 1.0f + .45f * R(), .45f + .55f * R(), i < 90000 ? 0.f : 1.f, 1, 0, 0, 0, 0});
  if (!theme && anim == 1) for (int i = 0; i < 260; i++) { float a = 3.1415927f * i / 259; pts.push_back({-1, 0, -210 * cosf(a), -210 * sinf(a), 1.3f, .8f, 1, 0, 0, 0, 0, 0}); }
  if (theme == 1) {                                      // pianeta, otto raggi, raggio, bagliori, stelle in corsa
    auto ex = [&](int h, int n) { for (int i = 0; i < n; i++) pts.push_back({R(), h == 0 || h == 4 ? 6.2831853f * R() : R(), R(), R(), 1.f + .5f * R(), 1, (float)h, 1, 0, 0, 0, 0}); };
    if (anim == 0) ex(0, 34000); if (anim == 0 || anim == 2) ex(1, 9000), ex(2, 30000); if (anim < 3) ex(3, anim == 1 ? 64000 : anim ? 5000 : 12000); if (anim < 2) ex(5, anim ? 24000 : 14000);
    if (anim == 3) for (int i = 0; i < 1500; i++) { float a = 6.2831853f * R(), l = 25 + 900 * sqrtf(R()), b = R(); for (int k = 0; k < 40; k++) pts.push_back({(k + R()) / 40, b, 1280 + l * cosf(a), 800 + l * sinf(a), 1.f + .4f * b, 1, 4, 1, 0, 0, 0, 0}); }
  }
  if (theme == 2) if (FILE *h = fopen((home + "/.local/share/blackhole/luna2.bin").c_str(), "rb")) { while (fread(d, 4, 6, h) == 6) pts.push_back({d[4], d[5], d[0], d[1], d[2], d[3], 0, 0, 0, 0, 0, 0}); fclose(h); }
  const float OX[4][4] = {{0}, {560, 1800, 1280, 1280}, {1052, 1052, 1280, 1052}, {1280, 1280, 1280, 1280}}, OY[4][4] = {{0}, {930, 830, 800, 800}, {769, 769, 800, 769}, {800, 800, 800, 800}};
  size_t nScene = pts.size(), nFly = 0;

  wl_display *dpy = 0; Surf lo, hi;
  if (!film) {
    dpy = wl_display_connect(0); if (!dpy) return 0;
    wl_registry_add_listener(wl_display_get_registry(dpy), &regL, 0); wl_display_roundtrip(dpy); wl_display_roundtrip(dpy);
    if (!comp || !shell || !vpr || !out_) return 0;
    makeSurf(lo, 1); makeSurf(hi, 3); while (!lo.ready || !hi.ready) if (!waitWl(dpy, 900)) return 0;
  }
  double tw = since();
  EGLDisplay ed = film ? eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0) : eglGetDisplay((EGLNativeDisplayType)dpy); eglInitialize(ed, 0, 0); eglBindAPI(EGL_OPENGL_ES_API);
  EGLint ca[] = {EGL_SURFACE_TYPE, film ? EGL_PBUFFER_BIT : EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE}, xa[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE}, nc;
  EGLConfig cfg; if (!eglChooseConfig(ed, ca, &cfg, 1, &nc) || nc < 1) return 0;
  EGLContext cx = eglCreateContext(ed, cfg, EGL_NO_CONTEXT, xa); if (!cx) nomem("contesto"); int W = mon.w, H = mon.h;
  if (film) { eglMakeCurrent(ed, EGL_NO_SURFACE, EGL_NO_SURFACE, cx); GLuint fb, rb; glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glGenRenderbuffers(1, &rb); glBindRenderbuffer(GL_RENDERBUFFER, rb); glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, W, H); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb); }
  else for (Surf *s : {&lo, &hi}) { s->w = wl_egl_window_create(s->s, W, H); s->e = eglCreateWindowSurface(ed, cfg, (EGLNativeWindowType)s->w, 0); if (!s->e) nomem("superficie"); eglMakeCurrent(ed, s->e, s->e, cx); eglSwapInterval(ed, 0); }
  GLuint pr = glCreateProgram(); glAttachShader(pr, sh(GL_VERTEX_SHADER, (string(HEAD) + SCENE[theme] + FLYS).c_str())); glAttachShader(pr, sh(GL_FRAGMENT_SHADER, FS)); glLinkProgram(pr); GLint lok; glGetProgramiv(pr, GL_LINK_STATUS, &lok);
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
  vector<uint8_t> wall, tf, A, Z, O3; int th[3] = {}, nf = 0;
  if (film) { size_t n = (size_t)W * H; A.resize(n * 4); Z.resize(n * 4); O3.resize(n * 3); wall.resize(n * 3); FILE *w = fopen(getenv("BH_WALL"), "rb"); int a, b, c; if (!w || fscanf(w, "P6 %d %d %d", &a, &b, &c) != 3 || fgetc(w) < 0 || fread(wall.data(), 1, n * 3, w) != n * 3) return 1; fclose(w);
    w = fopen(film, "rb"); if (!w || fread(th, 4, 3, w) != 3) return 1; tf.resize((size_t)th[0] * th[1] * 3 * th[2]); if (fread(tf.data(), 1, tf.size(), w) != tf.size()) return 1; fclose(w); }
  auto scene = [&](double k) { glUniform1i(U("mode"), 0); glUniform1f(U("scene"), k); glDrawArrays(GL_POINTS, 0, nScene); };
  while (true) {
    t = film ? nf++ / 60. : chrono::duration<double>(chrono::steady_clock::now() - T0).count() / slow; double dt = min(.05, t - last); last = t;
    double fl = start < 0 ? -1 : t - start, rev = fl < 0 ? 0 : clamp01((fl - total) / REVEAL), back = fl < 0 ? 0 : smooth(total, total + BACK, fl);
    if (back >= 1 || (t > 4 && start < 0)) break;
    spin += dt * smooth(0, .7, t) * (1 + .8 * t);
    // regia: posizione, grandezza e fame dei buchi neri
    double B = BOOM[theme][anim], eat = 0, pull = 0, sep = 1e5, bend = 0; float HO[8] = {1382.4f, 848, 1, 1, -9999, 0, 1, 0}; bool gone = fl >= 0;
    if (theme) ; else if (anim == 0) { eat = pow(clamp01((t - .15) / (B - .4)), 1.5); pull = smooth(B - .55, B - .06, t); HO[2] = 1 - smooth(B - .35, B - .04, t); }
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
    glUniform4fv(U("H"), 2, HO); glUniform4f(U("win"), win[0], win[1], win[2], win[3]); glUniform1f(U("eat"), eat); glUniform1f(U("pull"), pull); glUniform1f(U("sep"), sep); glUniform1f(U("bend"), bend); glUniform1i(U("anim"), anim); glUniform1i(U("style"), STYLE[theme][anim]); glUniform1f(U("T"), t); glUniform1f(U("B"), B); glUniform2f(U("O"), theme ? OX[theme][anim] : HO[0], theme ? OY[theme][anim] : HO[1]);
    if (start < 0) {                                     // aspetta la finestra e le posizioni delle scritte
      if (!haveWin && (haveWin = film ? t > .3 : kid && findWin(kid, win))) { winT = t; if (film) copy(FW, FW + 4, win); }
      FILE *h = haveWin ? fopen(ho.c_str(), "rb") : 0;
      if (h || (haveWin && t - winT > 1.2)) {
        if (!film) findWin(kid, win); float hd[2], q[4]; vector<V> fly;
        auto add = [&](float x, float y, float k, float delay) { fly.push_back({0, 0, 0, 0, 1.1f + .4f * R(), k, 0, 2, x, y, .08f + delay * SPREAD, R() * 900}); };
        for (int i = 0; i < 9000; i++) fly.push_back({0, 0, 0, 0, 1.f + .7f * R(), .5f + .5f * R(), 0, 3, 0, 0, 0, R() * 900});
        fly.push_back({0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0});
        if (h && fread(hd, 4, 2, h) == 2) {
          if (film) hd[0] = win[2], hd[1] = win[3];
          float ox = win[0] + (win[2] - hd[0] * hs) / 2, oy = win[1] + (win[3] - hd[1] * hs) / 2;     // kitty centra il testo nella finestra
          while (fread(q, 4, 4, h) == 4) add(ox + q[0] * hs, oy + q[1] * hs, q[2], q[3] < 0 ? .75f * R() : .15f + .7f * q[3] + .15f * R());
        }
        for (float s = 0, P = 2 * (win[2] + win[3]); s < P; s += 1.6f) {                    // il bordo della finestra
          float a = s, x, y; if (a < win[2]) x = a, y = 0; else if ((a -= win[2]) < win[3]) x = win[2], y = a; else if ((a -= win[3]) < win[2]) x = win[2] - a, y = win[3]; else x = 0, y = win[3] - (a - win[2]);
          add(win[0] + x, win[1] + y, .9f, .6f * R()); fly.back().R = 1; fly.back().f = s;
        }
        if (STYLE[theme][anim] == 4 && !body.empty()) for (auto &v : fly) { auto &b = body[size_t(R() * .9999f * body.size())]; v.x = b.first; v.y = b.second; }
        if (h) { fclose(h); if (!film) unlink(ho.c_str()); }
        nFly = fly.size(); pts.insert(pts.end(), fly.begin(), fly.end()); glBufferData(GL_ARRAY_BUFFER, pts.size() * sizeof(V), pts.data(), GL_STATIC_DRAW);
        start = max(t, BOOM[theme][anim]);
      }
    }
    glUniform1f(U("spin"), spin); glUniform1f(U("mixv"), smooth(.1, .8, t)); glUniform1f(U("boom"), fl); glUniform1f(U("dust"), 1 - rev);
    // sotto le finestre: lo sfondo in movimento; alla fine sfuma in quello fermo
    if (!film) eglMakeCurrent(ed, lo.e, lo.e, cx); glDisable(GL_SCISSOR_TEST); double k = 1 - back;
    glBlendFunc(GL_ONE, GL_ONE); glClearColor(4 / 255. , 4 / 255., 5 / 255., 1); glClear(GL_COLOR_BUFFER_BIT); scene(1);
    if (k < 1) { glBlendEquation(GL_FUNC_ADD); glBlendFunc(GL_ZERO, GL_CONSTANT_ALPHA); glBlendColor(0, 0, 0, k); glEnable(GL_BLEND);
      static GLuint fp = 0; if (!fp) { fp = glCreateProgram(); glAttachShader(fp, sh(GL_VERTEX_SHADER, "#version 300 es\nvoid main(){vec2 p=vec2(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.);gl_Position=vec4(p,0.,1.);}")); glAttachShader(fp, sh(GL_FRAGMENT_SHADER, "#version 300 es\nprecision mediump float;out vec4 o;void main(){o=vec4(0.);}")); glLinkProgram(fp); }
      glUseProgram(fp); glDrawArrays(GL_TRIANGLES, 0, 3); glUseProgram(pr); glBlendEquation(GL_MAX); glBlendFunc(GL_ONE, GL_ONE); }
    if (film) glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, A.data()); else if (!eglSwapBuffers(ed, lo.e)) nomem("swap");
    // sopra a tutto: copre la finestra finche' non e' composta, e i puntini in volo
    if (!film) eglMakeCurrent(ed, hi.e, hi.e, cx); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
    if (haveWin && rev < 1) {
      float m = 4 * mon.s, c = 1 - rev; glEnable(GL_SCISSOR_TEST); glScissor(win[0] - m, H - (win[1] + win[3] + m), win[2] + 2 * m, win[3] + 2 * m);
      glClearColor(4 / 255. * c, 4 / 255. * c, 5 / 255. * c, c); glClear(GL_COLOR_BUFFER_BIT); double s = 1 - smooth(.25, total - .15, fl); if (s > 0) scene(s); glDisable(GL_SCISSOR_TEST);
    }
    if (nFly) { glUniform1i(U("mode"), 1); glDrawArrays(GL_POINTS, nScene, nFly); }
    if (film) {                                          // compone a mano: sfondo, scena, finestra, puntini in volo
      glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, Z.data()); const uint8_t *tt = tf.data() + (size_t)th[0] * th[1] * 3 * (start < 0 ? 0 : int(max(0., t - start) * 20) % th[2]);
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { size_t q = (size_t)y * W + x, g = ((size_t)(H - 1 - y) * W + x) * 4; int c[3]; for (int k = 0; k < 3; k++) c[k] = A[g + k] + wall[q * 3 + k] * (255 - A[g + 3]) / 255;
        int wx = x - (int)FW[0], wy = y - (int)FW[1]; if (haveWin && wx >= -2 && wy >= -2 && wx < FW[2] + 2 && wy < FW[3] + 2) { bool in = wx >= 0 && wy >= 0 && wx < FW[2] && wy < FW[3]; for (int k = 0; k < 3; k++) c[k] = !in ? 218 : wx < th[0] && wy < th[1] ? tt[((size_t)wy * th[0] + wx) * 3 + k] : 4 + k / 2; }
        for (int k = 0; k < 3; k++) O3[q * 3 + k] = min(255, Z[g + k] + c[k] * (255 - Z[g + 3]) / 255); }
      if (fwrite(O3.data(), 1, O3.size(), stdout) != O3.size()) return 1; continue;
    }
    ready = false; wl_callback_add_listener(wl_surface_frame(hi.s), &cbL, 0); if (!eglSwapBuffers(ed, hi.e)) nomem("swap"); if (++frames == 2) spawn();
    while (!ready) if (!waitWl(dpy, 900)) nomem("nessuna risposta");
  }
  if (!film) unlink(ho.c_str());
  if (getenv("BH_DEBUG")) fprintf(stderr, "wayland %.3f gl %.3f  fps %.1f  tema %d animazione %d  finestra %.2fs  volo %.2fs  fine %.2fs  puntini %zu+%zu\n", tw, tg, frames / t, theme, anim, winT, start, t, nScene, nFly);
}
