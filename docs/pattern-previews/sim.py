#!/usr/bin/env python3
"""Pattern-preview renderer for the AR-Sandbox height-reactive overlay shortlist.

Renders each candidate pattern family as an animated GIF (with a mid-run terrain
"dig" so the height coupling is visible) plus two stills, composited over a
synthetic three-hill terrain with a sandbox-style topographic colormap + hillshade.

These are ILLUSTRATIVE previews (small numpy sims), not the GPU shaders themselves.
Each kernel is guarded (clip / nan_to_num) and wrapped so one failure can't sink
the batch; a manifest.json records what rendered and how long it took.
"""
import json, time, traceback
import numpy as np
from scipy import ndimage as ndi
from PIL import Image, ImageDraw
import matplotlib.cm as cm

# ----------------------------------------------------------------------------- config
W, H = 180, 135            # sim grid (4:3)
NFR = 48                   # frames per clip
DIG0, DIG1 = 18, 30        # dig ramps in over these frames
STILL_PRE, STILL_POST = 14, 46
UP = 3                     # display upscale factor -> 540x405
GIF_MS = 90
OUT = "~/Dev Stuff/AR-Sandbox/docs/pattern-previews"
rng_global = np.random.default_rng(7)

# ----------------------------------------------------------------------------- terrain
yy, xx = np.mgrid[0:H, 0:W].astype(np.float64)
FLOOR_CM, PEAKS = -4.0, [8.0, 16.0, 24.0]
# three raised-cosine hills across the scene (matches synth-kinect three-hill scene)
_hill_centres = [(0.28, 0.32), (0.52, 0.60), (0.76, 0.34)]
_hill_r = [0.22, 0.20, 0.18]

def _base_terrain_cm():
    e = np.full((H, W), FLOOR_CM)
    for (cx, cy), r, pk in zip(_hill_centres, _hill_r, PEAKS):
        d = np.sqrt(((xx / W) - cx) ** 2 + ((yy / H) - cy) ** 2) / r
        e = e + (pk - FLOOR_CM) * np.clip(0.5 * (1 + np.cos(np.pi * np.clip(d, 0, 1))), 0, 1)
    return e

BASE_CM = _base_terrain_cm()

# dig channel: a sinuous valley cutting through the middle hill, ramps in over DIG0..DIG1
_ty = np.linspace(0, 1, 240)
_path_x = (0.50 + 0.16 * np.sin(_ty * np.pi * 1.3)) * W
_path_y = _ty * H
def _dig_mask():
    # distance from every cell to the channel polyline
    px, py = _path_x[None, None, :], _path_y[None, None, :]
    d2 = (xx[..., None] - px) ** 2 + (yy[..., None] - py) ** 2
    dist = np.sqrt(d2.min(axis=2))
    width = 6.0
    return np.exp(-(dist ** 2) / (2 * width ** 2))
DIG_MASK = _dig_mask()
DIG_DEPTH_CM = 20.0

def terrain_cm(frame):
    r = np.clip((frame - DIG0) / max(1, (DIG1 - DIG0)), 0, 1)
    return BASE_CM - DIG_DEPTH_CM * DIG_MASK * r

def norm01(e_cm):
    return np.clip((e_cm - FLOOR_CM) / (PEAKS[-1] - FLOOR_CM), 0, 1)

# ----------------------------------------------------------------------------- colour
def _lut_from_stops(stops):
    xs = np.array([s[0] for s in stops])
    cols = np.array([s[1] for s in stops], float) / 255.0
    t = np.linspace(0, 1, 256)
    return np.stack([np.interp(t, xs, cols[:, k]) for k in range(3)], axis=1)

TOPO = _lut_from_stops([
    (0.00, (12, 34, 78)), (0.26, (28, 104, 158)), (0.42, (68, 168, 176)),
    (0.49, (214, 203, 150)), (0.58, (150, 176, 96)), (0.70, (92, 150, 70)),
    (0.82, (150, 116, 74)), (0.92, (124, 106, 100)), (1.00, (248, 248, 255)),
])

def _cm_lut(name):
    return cm.get_cmap(name)(np.linspace(0, 1, 256))[:, :3]

RAMP = {k: _cm_lut(v) for k, v in {
    'coral': 'magma', 'teal': 'viridis', 'fire': 'inferno', 'plasma': 'plasma',
    'ice': 'cool', 'ember': 'hot', 'gray': 'gray', 'spring': 'spring'}.items()}

def _banded(colors):
    lut = np.zeros((256, 3)); n = len(colors)
    for i, c in enumerate(colors):
        lut[int(i * 255 / n):int((i + 1) * 255 / n)] = np.array(c, float) / 255
    return lut
SAND = _banded([(30, 50, 90), (60, 150, 220), (120, 210, 120), (240, 210, 60), (220, 60, 40)])

def hillshade(e_cm):
    gy, gx = np.gradient(e_cm)
    nz = np.ones_like(e_cm)
    n = np.stack([-gx, -gy, nz], axis=2)
    n /= np.linalg.norm(n, axis=2, keepdims=True) + 1e-9
    ld = np.array([-0.6, -0.5, 0.62]); ld /= np.linalg.norm(ld)
    sh = np.clip((n * ld).sum(axis=2), 0, 1)
    return 0.55 + 0.45 * sh

def base_rgb(e_cm):
    idx = (norm01(e_cm) * 255).astype(int)
    rgb = TOPO[idx] * hillshade(e_cm)[..., None]
    return np.clip(rgb, 0, 1)

def composite(e_cm, field01, ramp, alpha):
    field01 = np.nan_to_num(np.clip(field01, 0, 1))
    alpha = np.nan_to_num(np.clip(alpha, 0, 1))[..., None]
    ov = ramp[(field01 * 255).astype(int)]
    out = base_rgb(e_cm) * (1 - alpha) + ov * alpha
    return np.clip(out, 0, 1)

def to_img(rgb01, smooth=True):
    a = (np.clip(rgb01, 0, 1) * 255).astype(np.uint8)
    im = Image.fromarray(a, 'RGB').resize((W * UP, H * UP),
                                          Image.BILINEAR if smooth else Image.NEAREST)
    return im

# diffusion helpers
def lap(f):
    return ndi.laplace(f, mode='reflect')
def blur(f, s):
    return ndi.gaussian_filter(f, s, mode='reflect')
def neigh4(f):
    k = np.array([[0, 1, 0], [1, 0, 1], [0, 1, 0]], float)
    return ndi.convolve(f, k, mode='reflect')

# =============================================================================
# Pattern kernels — each: reset(); step(frame)->(field01, ramp, alpha, smooth)
# =============================================================================

class Base:
    smooth = True
    def reset(self): pass

# --- 1. Erosion / river-network (D8 flow accumulation on the live terrain) ----
class Erosion(Base):
    smooth = True
    def step(self, frame):
        e = terrain_cm(frame)
        ef = e + 1e-3 * rng_global.standard_normal((H, W))  # break ties
        # D8 steepest-descent receiver index for every cell
        best = np.full((H, W), -1); bestdrop = np.zeros((H, W))
        flat = np.arange(H * W).reshape(H, W)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dx == 0 and dy == 0: continue
                en = np.roll(np.roll(ef, dy, 0), dx, 1)
                dist = np.hypot(dx, dy)
                drop = (ef - en) / dist
                idx = np.roll(np.roll(flat, dy, 0), dx, 1)
                take = drop > bestdrop
                best = np.where(take, idx, best); bestdrop = np.where(take, drop, bestdrop)
        recv = np.where(best < 0, flat, best).ravel()
        # accumulate upstream area by iterating scatter-add along receivers
        A = np.ones(H * W)
        for _ in range(90):
            contrib = np.zeros(H * W)
            np.add.at(contrib, recv, A)
            A = 1.0 + contrib
            A = np.minimum(A, 1e6)
        acc = np.log1p(A.reshape(H, W)); acc /= acc.max() + 1e-9
        chan = np.clip((acc - 0.30) / 0.70, 0, 1) ** 0.7
        alpha = np.clip((chan - 0.18) / 0.82, 0, 1) * 0.9   # floor kills flat-area speckle
        return chan, RAMP['ice'], alpha, True

# --- 2. FitzHugh-Nagumo (two-field Turing PDE; regime follows height) ---------
class FHN(Base):
    def _sub(self, e):
        Du, Dv, eps, b, dt = 1.0, 4.0, 0.06, 1.2, 0.05
        a = -0.28 + 0.55 * e                 # offset varies with elevation -> regime shift
        u, v = self.u, self.v
        self.u = np.clip(u + dt * (Du * lap(u) + u - u**3 - v), -3, 3)
        self.v = np.clip(v + dt * (Dv * lap(v) + eps * (u - b * v - a)), -3, 3)
    def reset(self):
        self.u = 0.1 * rng_global.standard_normal((H, W))
        self.v = 0.1 * rng_global.standard_normal((H, W))
        e = norm01(BASE_CM)
        for _ in range(4000):
            self._sub(e)                     # pre-evolve the Turing pattern
    def step(self, frame):
        e = norm01(terrain_cm(frame))
        for _ in range(30):
            self._sub(e)
        f = (self.u + 1.2) / 2.4
        return f, RAMP['plasma'], np.full((H, W), 0.82), True

# --- 3. Stateless fractal noise (fBm + slope domain-warp + curl advection) -----
class Noise(Base):
    def reset(self):
        self.oct = [blur(rng_global.standard_normal((H, W)), s) * a
                    for s, a in [(1, .5), (2, 1.), (4, 1.6), (8, 2.4)]]
        pot = blur(rng_global.standard_normal((H, W)), 6)
        gy, gx = np.gradient(pot)
        self.cx, self.cy = gy, -gx           # true 2D curl (rot90 of grad) = divergence-free
    def _fbm(self, gx, gy):
        acc = np.zeros((H, W)); amp = 1.0; tot = 0
        for o in self.oct:
            acc = acc + amp * ndi.map_coordinates(o, [yy + gy, xx + gx], order=1, mode='reflect')
            tot += amp; amp *= 0.55
        return acc / tot
    def step(self, frame):
        e = terrain_cm(frame)
        gy, gx = np.gradient(norm01(e))
        t = frame * 0.35
        warp = 26.0
        dx = warp * gx * 6 + 5 * np.cos(t) * self.cx
        dy = warp * gy * 6 + 5 * np.cos(t) * self.cy
        f = self._fbm(dx, dy)
        f = (f - f.min()) / (np.ptp(f) + 1e-9)
        return f, RAMP['teal'], np.full((H, W), 0.82), True

# --- 4. Spreading-activation excitable media (Greenberg-Hastings) -------------
class Excitable(Base):
    K = 8
    def reset(self):
        self.s = np.zeros((H, W), int)
        # a few broken wavefronts -> spirals
        for _ in range(5):
            cx, cy = rng_global.integers(20, W - 20), rng_global.integers(20, H - 20)
            self.s[cy:cy + 2, cx - 12:cx] = 1
            self.s[cy - 8:cy, cx - 12:cx + 12] = 3
    def step(self, frame):
        e = norm01(terrain_cm(frame))
        exc = (self.s == 1).astype(float)
        nb = neigh4(exc)
        p = 0.35 + 0.6 * e                      # excitability rises with elevation
        rest = self.s == 0
        fire = rest & ((nb >= 1) & (rng_global.random((H, W)) < p))
        spont = rest & (rng_global.random((H, W)) < 0.0006)
        ns = self.s.copy()
        ns[fire | spont] = 1
        moving = self.s >= 1
        ns[moving] = (self.s[moving] + 1) % self.K
        deep = terrain_cm(frame) < -1.0        # deep water = barrier
        ns[deep] = 0
        self.s = ns
        f = np.where(self.s == 1, 1.0, np.where(self.s >= 2, 0.35 * (1 - self.s / self.K), 0.0))
        return f, RAMP['ice'], np.clip(f * 1.4, 0, 0.9), False

# --- 5. Abelian sandpile with TERRAIN-MODULATED toppling threshold ------------
class Sandpile(Base):
    smooth = False
    def reset(self):
        self.h = rng_global.integers(0, 5, (H, W)).astype(int)
    def step(self, frame):
        e = norm01(terrain_cm(frame))
        T = np.clip((5 - np.round(1 * (1 - e))).astype(int), 4, 5)  # novel: threshold from height
        self.h += (rng_global.random((H, W)) < 0.14).astype(int)                     # sparse drive
        self.h -= ((rng_global.random((H, W)) < 0.12) & (self.h > 0)).astype(int)    # bulk dissipation
        for _ in range(24):
            self.h[0, :] = 0; self.h[-1, :] = 0; self.h[:, 0] = 0; self.h[:, -1] = 0  # open-boundary sink
            fire = self.h >= T
            if not fire.any(): break
            self.h = self.h - fire * 4          # Abelian topple: remove 4, give 1 to each neighbour
            add = np.zeros((H, W), int)
            for ax, sh in [(0, 1), (0, -1), (1, 1), (1, -1)]:
                add += np.roll(fire.astype(int), sh, ax)
            self.h = self.h + add
        f = np.clip(self.h, 0, 4) / 4.0             # discrete grain buckets 0-4
        return f, SAND, np.clip(self.h / 4.0, 0, 1) * 0.82, False

# --- 6. Cyclic aggregation (grid DLA-style; stick prob from a height texture) --
class CyclicDLA(Base):
    smooth = False
    MAXAGE = 22
    def reset(self):
        self.age = np.zeros((H, W), int)
        ys = rng_global.integers(0, H, 15); xs = rng_global.integers(0, W, 15)
        self.age[ys, xs] = 1                        # a few scattered interior seeds
        self.age[:, :2] = 1; self.age[:, -2:] = 1   # + both edges
    def step(self, frame):
        e = norm01(terrain_cm(frame))
        occ = self.age > 0
        perim = (neigh4(occ.astype(float)) > 0) & (~occ)
        stick = 0.05 + 0.30 * (1 - e)               # aggregate in the valleys
        newocc = perim & (rng_global.random((H, W)) < stick)
        self.age[occ] += 1
        self.age[self.age > self.MAXAGE] = 0        # cyclic decay -> crawling front
        self.age[newocc] = 1
        f = np.clip(self.age / self.MAXAGE, 0, 1)
        return f, RAMP['ice'], (self.age > 0).astype(float) * 0.9, False

# --- 7. Reaction-diffusion vein / filament network (Gray-Scott worm regime) ---
class Venation(Base):
    def _sub(self, e):
        F, Du, Dv, dt = 0.037, 0.16, 0.08, 1.0
        k = 0.058 + 0.006 * e                # vein density varies with elevation
        u, v = self.u, self.v; uvv = u * v * v
        self.u = np.clip(u + dt * (Du * lap(u) - uvv + F * (1 - u)), 0, 1)
        self.v = np.clip(v + dt * (Dv * lap(v) + uvv - (F + k) * v), 0, 1)
    def reset(self):
        self.u = np.ones((H, W)); self.v = np.zeros((H, W))
        s = (slice(H // 2 - 10, H // 2 + 10), slice(W // 2 - 10, W // 2 + 10))
        self.v[s] = 0.5; self.u[s] = 0.25
        self.v += 0.02 * rng_global.standard_normal((H, W))
        e = norm01(BASE_CM)
        for _ in range(2600):
            self._sub(e)                     # pre-grow the network
    def step(self, frame):
        e = norm01(terrain_cm(frame))
        for _ in range(15):
            self._sub(e)
        veins = np.clip((self.v - 0.18) / 0.28, 0, 1)   # thin bright veins on transparent
        return veins, RAMP['fire'], np.clip(veins * 1.4, 0, 0.95), True

# --- 8. Laplacian growth / dielectric breakdown (lightning), height-biased ----
class DBM(Base):
    smooth = False
    def reset(self):
        self.occ = np.zeros((H, W), bool)
        self.occ[3, W // 2 - 1:W // 2 + 2] = True
        self.age = np.zeros((H, W)); self.age[3, W // 2] = 1
        self.phi = np.linspace(0, 1, H)[:, None] * np.ones((1, W))
        self.t = 1
    def _relax(self, e):
        for _ in range(18):
            self.phi = 0.25 * (np.roll(self.phi, 1, 0) + np.roll(self.phi, -1, 0)
                               + np.roll(self.phi, 1, 1) + np.roll(self.phi, -1, 1))
            self.phi += 0.06 * (e - 0.5)           # elevation biases the field
            self.phi[self.occ] = 0.0
            self.phi[0, :] = 0.0; self.phi[-1, :] = 1.0
            self.phi = np.clip(self.phi, 0, 1)
    def step(self, frame):
        e = norm01(terrain_cm(frame))
        self._relax(e)
        for _ in range(12):                         # grow several sites per frame
            perim = (neigh4(self.occ.astype(float)) > 0) & (~self.occ)
            if not perim.any(): break
            w = np.where(perim, self.phi ** 3 + 1e-6, 0.0)
            w = w / w.sum()
            pick = rng_global.choice(H * W, p=w.ravel())
            py, px = divmod(pick, W)
            self.occ[py, px] = True; self.t += 1; self.age[py, px] = self.t
            self.phi[py, px] = 0.0                   # spread picks out within the frame
        f = np.where(self.occ, 0.4 + 0.6 * self.age / (self.t + 1), 0.0)
        return f, RAMP['ice'], self.occ.astype(float) * 0.95, False

# --- 9. Ulam-Warburton automaton (elevation band-gated) -----------------------
class UlamWarburton(Base):
    smooth = False
    def reset(self):
        self.on = np.zeros((H, W), bool)
        self.on[H // 2, W // 2] = True
        self.age = np.zeros((H, W)); self.age[H // 2, W // 2] = 1
        self.t = 1
    def step(self, frame):
        e = norm01(terrain_cm(frame))
        if frame % 2 == 0:                          # slow it so it doesn't saturate
            cnt = neigh4(self.on.astype(float))
            band = (e > 0.30) & (e < 0.80)          # only grow inside a height band
            new = (~self.on) & (cnt == 1) & band
            self.t += 1
            self.age[new] = self.t
            self.on |= new
        f = np.where(self.on, 0.35 + 0.65 * self.age / (self.t + 1), 0.0)
        return f, RAMP['plasma'], self.on.astype(float) * 0.9, False

# --- 10. Trail-field transport network (vectorised Physarum agents) -----------
class Physarum(Base):
    N = 7000
    def reset(self):
        self.px = rng_global.uniform(0, W, self.N)
        self.py = rng_global.uniform(0, H, self.N)
        self.th = rng_global.uniform(0, 2 * np.pi, self.N)
        self.trail = np.zeros((H, W))
    def _sense(self, ang, e):
        sx = np.clip(self.px + 9 * np.cos(self.th + ang), 0, W - 1).astype(int)
        sy = np.clip(self.py + 9 * np.sin(self.th + ang), 0, H - 1).astype(int)
        return self.trail[sy, sx] - 1.5 * e[sy, sx]     # attracted to trail, avoids high ground
    def step(self, frame):
        e = norm01(terrain_cm(frame))
        c, l, r = self._sense(0, e), self._sense(0.6, e), self._sense(-0.6, e)
        turn = np.where(l > r, 0.5, -0.5)
        self.th = np.where((c >= l) & (c >= r), self.th, self.th + turn) \
            + 0.15 * rng_global.standard_normal(self.N)
        gy, gx = np.gradient(e)
        slope = gx[np.clip(self.py, 0, H - 1).astype(int), np.clip(self.px, 0, W - 1).astype(int)]
        step = 0.9 * (1.0 - 0.5 * np.clip(np.abs(slope) * 8, 0, 1))
        self.px = (self.px + step * np.cos(self.th)) % W
        self.py = (self.py + step * np.sin(self.th)) % H
        ix, iy = self.px.astype(int), self.py.astype(int)
        np.add.at(self.trail, (iy, ix), 1.0)
        self.trail = 0.92 * blur(self.trail, 0.7)
        f = np.clip(self.trail / (np.percentile(self.trail, 99.5) + 1e-6), 0, 1)
        return f, RAMP['teal'], np.clip(f * 1.3, 0, 0.9), True

# --- 11. SmoothLife (wide annulus kernel via FFT) -----------------------------
class SmoothLife(Base):
    def reset(self):
        ri, ro = 4.0, 12.0
        Y, X = np.mgrid[-H // 2:H // 2, -W // 2:W // 2]
        rad = np.hypot(X, Y)
        inner = (rad < ri).astype(float)
        outer = ((rad >= ri) & (rad < ro)).astype(float)
        self.Kd = np.fft.rfft2(np.fft.ifftshift(inner / inner.sum()))
        self.Kr = np.fft.rfft2(np.fft.ifftshift(outer / outer.sum()))
        self.f = (rng_global.random((H, W)) < 0.5).astype(float)
    @staticmethod
    def _sig(x, a, w):
        return 1.0 / (1.0 + np.exp(-(x - a) * 4.0 / w))
    def step(self, frame):
        e = norm01(terrain_cm(frame))
        F = np.fft.rfft2(self.f)
        m = np.fft.irfft2(F * self.Kd, s=(H, W))
        n = np.fft.irfft2(F * self.Kr, s=(H, W))
        b1 = 0.257 + 0.02 * e            # birth interval shifts with elevation
        b2, d1, d2 = 0.336, 0.365, 0.549
        alive = self._sig(m, 0.5, 0.147)
        birth = self._sig(n, b1, 0.028) * (1 - self._sig(n, b2, 0.028))
        surv = self._sig(n, d1, 0.028) * (1 - self._sig(n, d2, 0.028))
        target = (1 - alive) * birth + alive * surv
        self.f = np.clip(self.f + 0.25 * (2 * target - 1), 0, 1)
        return self.f, RAMP['coral'], np.full((H, W), 0.72), True

# --- 12. Space colonization (branching skeleton; NOT a texture field) ---------
class SpaceColonization(Base):
    smooth = True
    def reset(self):
        self.segs = []          # list of ((x0,y0),(x1,y1),age)
        self.nodes = [np.array([W * 0.52, H * 0.95])]
        self._seed_attractors(0)
        self.t = 0
    def _seed_attractors(self, frame):
        e = norm01(terrain_cm(frame))
        n = 900
        cand = np.stack([rng_global.uniform(0, W, n * 3), rng_global.uniform(0, H, n * 3)], 1)
        pe = e[np.clip(cand[:, 1], 0, H - 1).astype(int), np.clip(cand[:, 0], 0, W - 1).astype(int)]
        keep = rng_global.random(n * 3) < (0.15 + 0.85 * (1 - pe))   # denser in valleys
        self.attr = cand[keep][:n]
    def step(self, frame):
        self.t += 1
        if frame in (DIG1,):     # after the dig, drop fresh attractors in the channel
            self._seed_attractors(frame)
        infl, kill, stepd = 34.0, 7.0, 3.2
        nodes = np.array(self.nodes)
        for _ in range(3):
            if len(self.attr) == 0 or len(nodes) == 0: break
            d = np.linalg.norm(self.attr[:, None, :] - nodes[None, :, :], axis=2)
            nearest = d.argmin(axis=1)
            within = d[np.arange(len(self.attr)), nearest] < infl
            grew = {}
            for ai in np.where(within)[0]:
                ni = nearest[ai]
                grew.setdefault(ni, []).append(self.attr[ai] - nodes[ni])
            new_nodes = []
            for ni, dirs in grew.items():
                v = np.mean(dirs, axis=0); v = v / (np.linalg.norm(v) + 1e-9)
                np_ = nodes[ni] + stepd * v
                self.segs.append((tuple(nodes[ni]), tuple(np_), self.t))
                new_nodes.append(np_)
            if new_nodes:
                nodes = np.vstack([nodes, np.array(new_nodes)])
            if len(self.attr):
                dk = np.linalg.norm(self.attr[:, None, :] - nodes[None, :, :], axis=2).min(axis=1)
                self.attr = self.attr[dk > kill]
        self.nodes = [n for n in nodes]
        # rasterise branches over the terrain via PIL
        e = terrain_cm(frame)
        im = to_img(base_rgb(e), smooth=True)
        dr = ImageDraw.Draw(im, 'RGBA')
        for (x0, y0), (x1, y1), age in self.segs:
            a = int(120 + 135 * min(1, age / (self.t + 1)))
            dr.line([x0 * UP, y0 * UP, x1 * UP, y1 * UP], fill=(255, 210, 120, a), width=2)
        return ('IMG', im)

# ----------------------------------------------------------------------------- registry
CANDS = [
    ("01-erosion", "Erosion / river-network formation", Erosion()),
    ("02-fhn", "Two-field Turing PDE (FitzHugh-Nagumo)", FHN()),
    ("03-noise", "Stateless fractal noise (fBm + warp + curl)", Noise()),
    ("04-excitable", "Spreading-activation excitable media", Excitable()),
    ("05-sandpile", "Self-organized-criticality sandpile", Sandpile()),
    ("06-cyclicdla", "Cyclic grid aggregation (DLA-style)", CyclicDLA()),
    ("07-venation", "Reaction-diffusion vein network", Venation()),
    ("08-dbm", "Laplacian growth / dielectric breakdown", DBM()),
    ("09-ulamwarburton", "Ulam-Warburton lattice", UlamWarburton()),
    ("10-physarum", "Trail-field transport network (Physarum)", Physarum()),
    ("11-smoothlife", "SmoothLife wide-kernel automaton", SmoothLife()),
    ("12-spacecol", "Space colonization (branching skeleton)", SpaceColonization()),
]

def render_one(slug, title, sim):
    sim.reset()
    frames, pre, post = [], None, None
    for fr in range(NFR):
        out = sim.step(fr)
        if isinstance(out[0], str) and out[0] == 'IMG':
            im = out[1]
        else:
            field, ramp, alpha, smooth = out
            im = to_img(composite(terrain_cm(fr), field, ramp, alpha), smooth=smooth)
        frames.append(im.convert('P', palette=Image.ADAPTIVE, colors=128))
        if fr == STILL_PRE: pre = im.copy()
        if fr == STILL_POST: post = im.copy()
    frames[0].save(f"{OUT}/{slug}.gif", save_all=True, append_images=frames[1:],
                   duration=GIF_MS, loop=0, disposal=2, optimize=True)
    (pre or frames[0].convert('RGB')).save(f"{OUT}/{slug}-pre.png")
    (post or frames[-1].convert('RGB')).save(f"{OUT}/{slug}-post.png")
    return {"slug": slug, "title": title, "ok": True}

def main():
    manifest = []
    for slug, title, sim in CANDS:
        t0 = time.time()
        try:
            r = render_one(slug, title, sim)
            r["secs"] = round(time.time() - t0, 1)
            print(f"OK  {slug:20s} {r['secs']:5.1f}s")
        except Exception as ex:
            r = {"slug": slug, "title": title, "ok": False, "err": str(ex)}
            print(f"ERR {slug:20s} {ex}")
            traceback.print_exc()
        manifest.append(r)
    json.dump(manifest, open(f"{OUT}/manifest.json", "w"), indent=1)
    print("done:", sum(m["ok"] for m in manifest), "/", len(manifest))

if __name__ == "__main__":
    main()
