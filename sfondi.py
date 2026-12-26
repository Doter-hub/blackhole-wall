"""Mappe di luce degli sfondi: python sfondi.py CARTELLA - [quali...]   (poi ci pensa punti.cpp)
morte-nera e vortice sono disegnati da zero; anche la luna; al posto di "-" si puo' passare un'immagine 735x420 con una luna di cui tenere lo sfondo."""
import subprocess
import sys
import numpy as np

W, H, OUT = 2560, 1600, sys.argv[1]
y, x = np.mgrid[0:H, 0:W].astype(np.float32) + .5
S = lambda a, b, v: (lambda k: k * k * (3 - 2 * k))(np.clip((v - a) / (b - a), 0, 1))  # noqa: E731


def noise(u, v, seed):                          # rumore a valori, morbido
    g = np.random.default_rng(seed).random((256, 256)).astype(np.float32)
    i, j = np.floor(u).astype(int), np.floor(v).astype(int); f, h = u - i, v - j
    f, h = f * f * (3 - 2 * f), h * h * (3 - 2 * h); a = lambda p, q: g[(j + q) & 255, (i + p) & 255]  # noqa: E731
    return (a(0, 0) * (1 - f) + a(1, 0) * f) * (1 - h) + (a(0, 1) * (1 - f) + a(1, 1) * f) * h


def fbm(u, v, seed, n=4):
    return sum(noise(u * 2 ** k, v * 2 ** k, seed + k) / 2 ** k for k in range(n)) / sum(1 / 2 ** k for k in range(n))


def cell(u, v, seed):
    g = np.random.default_rng(seed).random((256, 256)).astype(np.float32)
    return g[np.floor(v).astype(int) & 255, np.floor(u).astype(int) & 255]


def save(name, t, u, v):
    np.stack([t, u, v], -1).astype(np.float32).tofile(f"{OUT}/{name}.f32")


# ---------------------------------------------------------------- la Morte Nera, in costruzione
def morte():
    cx, cy, R = 1800, 830, 500
    X, Y = (x - cx) / R, (cy - y) / R
    r2 = X * X + Y * Y; Z = np.sqrt(np.maximum(0, 1 - r2)); body = r2 < 1
    L = np.array([.30, .62, .72]); L /= np.linalg.norm(L)
    light = np.maximum(0, X * L[0] + Y * L[1] + Z * L[2])
    light = .10 + 1.5 * light ** 1.7 * (1 - .72 * S(.05, -.75, X + .35 * Y)) + .16 * S(.0, -.9, Y) * np.maximum(0, X + .75)       # la sinistra resta in ombra
    lat, lon = np.arcsin(np.clip(Y, -1, 1)), np.arctan2(X, Z)
    pan = .55 + .5 * cell(lon * 11 + 40 + 3 * cell(lat * 9 + 40, 0 * lat, 3), lat * 9 + 40, 1)          # pannelli
    pan *= .72 + .42 * cell(lon * 46 + 90, lat * 15 + 90, 2)
    seam = np.minimum(np.abs((lat * 9 + 40) % 1 - .5) * 2, 1); pan *= 1 - .55 * S(.93, 1, seam)          # giunture
    pan *= .85 + .3 * noise(lon * 90 + 200, lat * 5 + 30, 5)                                           # righe verticali
    t = light * pan
    band = np.abs(Y + .035 * Z + .03)                                                                 # trincea equatoriale
    t = np.where(band < .010, t * .05, np.where(band < .024, t * 1.5 + .03, t))
    d = np.array([-.33, .40, 0]); d[2] = np.sqrt(1 - d[0] ** 2 - d[1] ** 2)
    c = np.arccos(np.clip(X * d[0] + Y * d[1] + Z * d[2], -1, 1)); rd = .305                          # il piatto del laser
    side = (X - d[0]) * -.62 + (Y - d[1]) * -.78                                                      # mezzaluna di luce in basso a sinistra
    dish = .035 + .55 * S(.12, .28, side) * S(.0, .06, rd - c) + .05 * (np.abs((c * 22) % 1 - .5) < .1)
    dish = np.where(c < .028, .5, dish); t = np.where(c < rd, dish, t); t = np.where(np.abs(c - rd) < .012, .28 + .5 * light, t)
    streak = fbm(X * 7 + 60, Y * 62 + 60, 11, 3); big = fbm(X * 3.2 + 20, Y * 5 + 20, 17, 3)          # impalcature orizzontali
    lim = np.interp(Y, [-1, -.75, -.45, -.12, -.05, .06, .3, .6, .9, 1], [.34, .42, .62, .92, 1.2, 1.2, .68, .42, .16, .08])
    miss = S(-.30, .10, X - lim + (streak - .5) * .95 + (big - .5) * .5)
    skel = (np.abs((Y * 34) % 1 - .5) < .16) * (streak > .42) * S(.95, .45, X - lim + .5)              # solai scoperti
    t = np.where(c < rd, t, t * (1 - miss) + miss * skel * (.10 + .55 * light) * .8)
    hole = S(.56, .68, fbm(X * 4 + 9, Y * 11 + 9, 23, 4) + .07 * S(-.12, -.4, Y) - .25 * S(-.12, .05, Y)); t = np.where(c < rd, t, t * (1 - .93 * hole))
    t = np.where(body, np.maximum(t, 0) * .82, 0); solid = body & (t > .004)
    stars = .0045 + .012 * np.maximum(0, fbm(x / 420 + 3, y / 420 + 3, 31) - .45)
    for sx, sy, sr in ((1676, 268, 9), (318, 1390, 8), (2024, 26, 6), (1854, 92, 5), (2514, 440, 6), (2368, 488, 4), (700, 470, 4), (1080, 760, 3)):
        q = np.hypot(x - sx, y - sy); stars += 1.2 * np.exp(-(q / sr) ** 2) + .10 * np.exp(-q / (sr * 2.4)) + .5 * np.exp(-np.abs(x - sx) / (sr * 2.2) - np.abs(y - sy) / 1.6) + .5 * np.exp(-np.abs(y - sy) / (sr * 2.2) - np.abs(x - sx) / 1.6)
    save("morte-nera", np.where(body & (r2 < .999), np.where(solid, t, .0004), stars), np.where(solid, np.where(c < rd, 2, 1), 0), np.where(solid, Z, 0))


# ---------------------------------------------------------------- la luna tra le mani
def blur(a, s):
    k = int(3 * s) | 1; q = np.exp(-(np.arange(-k, k + 1) / s) ** 2 / 2); q /= q.sum()
    a = np.apply_along_axis(lambda m: np.convolve(m, q, "same"), 0, a); return np.apply_along_axis(lambda m: np.convolve(m, q, "same"), 1, a)


def luna(img):
    w, h, z = 735, 420, 3.62
    if img:
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", img, "-vf", "format=gray", "-f", "rawvideo", "-"], capture_output=True, check=True).stdout
        a = np.frombuffer(raw, np.uint8).reshape(h, w).astype(np.float32) / 255
        f, m = blur(a, 1.5), blur(a, 3.4)           # la grana sparisce, i contorni restano
        k = S(.10, .35, m); g = f * k + m * (1 - k)
        u, v = (x - W / 2) / z + w / 2, (y - H / 2 - 20) / z + h / 2                              # ingrandimento bicubico, morbido
        iu, iv = np.clip(np.floor(u - .5).astype(int), 0, w - 2), np.clip(np.floor(v - .5).astype(int), 0, h - 2); fu, fv = np.clip(u - .5 - iu, 0, 1), np.clip(v - .5 - iv, 0, 1)
        fu, fv = fu * fu * (3 - 2 * fu), fv * fv * (3 - 2 * fv)
        t = (g[iv, iu] * (1 - fu) + g[iv, iu + 1] * fu) * (1 - fv) + (g[iv + 1, iu] * (1 - fu) + g[iv + 1, iu + 1] * fu) * fv
        t = np.where((u < 1) | (v < 1) | (u > w - 1) | (v > h - 1), 0, t)
    else:                                       # senza foto: la luna da sola, con un alone di polvere
        q = np.hypot(x - ((304.5 - w / 2) * z + W / 2), y - ((196 - h / 2) * z + H / 2 + 20)) / (81.5 * z)
        t = (.62 * np.exp(-np.maximum(0, q - 1) / .10) + .30 * np.exp(-np.maximum(0, q - 1) / .55)) * (.25 + 1.3 * fbm(x / 70, y / 70, 61))
    cx, cy, R = (304.5 - w / 2) * z + W / 2, (196 - h / 2) * z + H / 2 + 20, 81.5 * z
    X, Y = (x - cx) / R, (cy - y) / R; r2 = X * X + Y * Y; Z = np.sqrt(np.maximum(0, 1 - r2)); body = r2 < 1
    sea = 0
    for mx, my, a1, b1, s in ((-.52, .12, .30, .26, .75), (.38, -.22, .46, .30, .9), (.05, -.02, .2, .14, .35), (-.1, .55, .26, .12, .4), (.55, .35, .16, .13, .4)):
        q = np.hypot((X - mx) / a1, (Y - my) / b1) + 1.1 * (fbm(X * 5 + 30, Y * 5 + 30, 41) - .5); sea = np.maximum(sea, s * S(1.15, .55, q))
    moon = (.62 + .5 * fbm(X * 9 + 5, Y * 9 + 5, 47)) * (1 - .86 * sea) * (.45 + .6 * Z ** .6)
    gr = np.random.default_rng(8)
    for _ in range(46):                         # crateri
        a0, r0, rr = gr.random() * 6.283, np.sqrt(gr.random()) * .93, .018 + .06 * gr.random() ** 3
        q = np.hypot(X - r0 * np.cos(a0), Y - r0 * np.sin(a0)) / rr; moon *= 1 - .55 * np.exp(-(q / .75) ** 4); moon += .30 * np.exp(-((q - 1.05) / .22) ** 2)
    moon += .5 * S(.93, .995, np.sqrt(r2)) * S(-.4, .5, X - .4 * Y)
    hand = S(.05, -.05, Y + .42 + .70 * (X + 1.07) + .05 * np.sin(X * 7)) * body * bool(img)                                # le dita davanti alla luna
    front = body & (hand < .5); t = np.where(front, np.minimum(1, moon) * .8, t ** 1.35 * .95)
    t = np.where((t < .02) & ~front, .0042, t); near = np.hypot(x - cx, y - cy)
    hands = bool(img) & ~front & (t > .012) & (((X > 1.35) & (Y < .62)) | ((Y < -.22) & ~((X > .8) & (X <= 1.35) & (Y > -.55))))                              # tutto il resto e' polvere e luce
    side = S(-1.6, 2.0, X); q4 = blur(hands[::8, ::8].astype(np.float32), 7)                                # quanto ogni punto segue la mano: sfumato, cosi' niente strappi
    gx, gy = np.clip(x / 8, 0, q4.shape[1] - 1.001), np.clip(y / 8, 0, q4.shape[0] - 1.001); ix, iy = gx.astype(int), gy.astype(int); gx, gy = gx - ix, gy - iy
    seg = (q4[iy, ix] * (1 - gx) + q4[iy, ix + 1] * gx) * (1 - gy) + (q4[iy + 1, ix] * (1 - gx) + q4[iy + 1, ix + 1] * gx) * gy   # senza gradini: niente strisce quando si muove
    save("luna", t, np.where(front, 1 if img else .9, np.where(hands, 2, 0) + np.where(front, 0, .4 * seg)), np.where(front, Z, side))
    # quello che la luna nasconde: luce e dita che continuano dietro, e lo spicchio di luna coperto dalle dita
    out = (~body & (near < 1.6 * R)).astype(np.float32)[::4, ::4]; num, den = blur(np.minimum(t, .7)[::4, ::4] * out, 22), blur(out, 22)
    back = np.kron(num / np.maximum(den, 1e-3), np.ones((4, 4), np.float32))[:H, :W]; back = blur(back[::2, ::2], 6).repeat(2, 0).repeat(2, 1)
    back *= (.45 + .75 * S(.30, 1, np.sqrt(r2))) * (.35 + 1.3 * fbm(x / 34, y / 34, 61))
    save("luna-dietro", np.where(body & (hand < .5), back, 0), -.1 - .4 * seg, side)
    save("luna-spicchio", np.where(body & (hand >= .5), np.minimum(1, moon) * .8, 0), np.full_like(t, 1.3), Z)
    print("luna", cx, cy, R, file=sys.stderr)


# ---------------------------------------------------------------- il vortice di trattini (stessa formula dell'animazione)
def vortice():
    g = np.random.default_rng(12); n, m = 1500, 26
    r = 560 + 520 * g.beta(2.2, 2.6, n) + 90 * (g.random(n) < .06) * g.random(n); a = g.random(n) * 6.28319; k = g.integers(5, 10, n); off = g.normal(0, 20, n)
    size, lum, luck = 1.05 + .5 * g.random(n), .55 + .45 * g.random(n), g.random(n); d = []
    for i in range(m):
        q = i / (m - 1); d.append(np.stack([r, a, k, np.full(n, q), size * (1 - .35 * abs(2 * q - 1) ** 3), lum, luck, off], 1))
    d = np.concatenate(d).astype(np.float32); d.tofile(f"{OUT}/vortice.bin")
    w = d[:, 1] - d[:, 3] * 46 / d[:, 0]; ex, ey = np.cos(w) * d[:, 0], np.sin(w) * d[:, 0] * .40 + d[:, 7]; c, s = np.cos(-.21), np.sin(-.21)
    px, py = 1280 + c * ex - s * ey, 800 + s * ex + c * ey; al = d[:, 5] * (.10 + .90 * (.5 + .5 * np.sin(w + .55)) ** 1.5); A = np.zeros((H, W), np.float32)
    for X, Y, R, L in zip(px, py, d[:, 4], al):
        x0, y0 = int(X) - 3, int(Y) - 3
        if 0 <= x0 < W - 7 and 0 <= y0 < H - 7:
            z = np.clip(R + .5 - np.hypot(x[y0:y0 + 7, x0:x0 + 7] - X, y[y0:y0 + 7, x0:x0 + 7] - Y), 0, 1) * L; A[y0:y0 + 7, x0:x0 + 7] = np.maximum(A[y0:y0 + 7, x0:x0 + 7], z)
    B, C = np.array([4, 4, 5]), np.array([242, 239, 232])
    with open(f"{OUT}/vortice.ppm", "wb") as f:
        f.write(b"P6\n%d %d\n255\n" % (W, H)); f.write((B + (C - B) * A[..., None] + .5).astype(np.uint8).tobytes())


if __name__ == "__main__":
    todo = sys.argv[3:] or ["morte-nera", "luna", "vortice"]
    if "morte-nera" in todo:
        morte()
    if "luna" in todo:
        luna(sys.argv[2] if sys.argv[2] != "-" else None)
    if "vortice" in todo:
        vortice()
