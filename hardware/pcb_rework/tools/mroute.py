# Small grid maze router (2 layers) on top of the WIP copper. Units mm, Y up.
# usage: from mroute import Board; b=Board('cu.json'); path=b.route(net,w,src,dst,...)
import json, math, heapq, sys
import numpy as np
sys.path.insert(0, __file__.rsplit('\\', 1)[0].rsplit('/', 1)[0])
import pl, ldrc
K = 0.0254
R = 0.05  # grid mm


class Board:
    def __init__(self, cu):
        d = json.load(open(cu))
        H = pl.H
        self.T = [(l[0]*K, l[1]*K+H, l[2]*K, l[3]*K+H, l[4]*K, l[5], l[6]) for l in d['L'] if l[5] in (1, 2)]
        self.V = [(v[0]*K, v[1]*K+H, v[2]*K, v[3]*K, v[4]) for v in d['V']]
        self.pads = ldrc.pads_all(pl.pl)
        self.nx, self.ny = int(pl.W/R)+1, int(pl.H/R)+1
        xs = np.arange(self.nx)*R; ys = np.arange(self.ny)*R
        self.X, self.Y = np.meshgrid(xs, ys, indexing='ij')
        self.maxn = 3_000_000
        self.forbid = []  # (layer, x0,y0,x1,y1) rectangles forbidden for routing

    def _win(self, x0, y0, x1, y1):
        i0 = max(0, int(x0/R)-1); i1 = min(self.nx, int(x1/R)+2)
        j0 = max(0, int(y0/R)-1); j1 = min(self.ny, int(y1/R)+2)
        return i0, i1, j0, j1

    def _seg(self, m, ax, ay, bx, by, r):
        i0, i1, j0, j1 = self._win(min(ax, bx)-r, min(ay, by)-r, max(ax, bx)+r, max(ay, by)+r)
        X = self.X[i0:i1, j0:j1]; Y = self.Y[i0:i1, j0:j1]
        dx, dy = bx-ax, by-ay; L = dx*dx+dy*dy
        t = np.zeros_like(X) if L == 0 else np.clip(((X-ax)*dx+(Y-ay)*dy)/L, 0, 1)
        m[i0:i1, j0:j1] |= np.hypot(ax+t*dx-X, ay+t*dy-Y) <= r

    def _rect(self, m, cx, cy, w, h, r):
        i0, i1, j0, j1 = self._win(cx-w/2-r, cy-h/2-r, cx+w/2+r, cy+h/2+r)
        X = self.X[i0:i1, j0:j1]; Y = self.Y[i0:i1, j0:j1]
        ddx = np.maximum(np.abs(X-cx)-w/2, 0); ddy = np.maximum(np.abs(Y-cy)-h/2, 0)
        m[i0:i1, j0:j1] |= np.hypot(ddx, ddy) <= r

    def masks(self, net, w, clr, viad=0.6):
        """blocked[layer] for track centre of width w; vblock for via centre."""
        B = {1: np.zeros((self.nx, self.ny), bool), 2: np.zeros((self.nx, self.ny), bool)}
        VB = np.zeros((self.nx, self.ny), bool)
        for rr, tgt in ((w/2+clr, None), (viad/2+clr, 'v')):
            for p in self.pads:
                if p['net'] == net and not tgt: continue
                for L in p['layers']:
                    m = VB if tgt else B[L]
                    if p['round']: self._seg(m, p['x'], p['y'], p['x'], p['y'], p['w']/2+rr)
                    else: self._rect(m, p['x'], p['y'], p['w'], p['h'], rr)
            for t in self.T:
                if t[6] == net: continue
                m = VB if tgt else B[t[5]]
                self._seg(m, t[0], t[1], t[2], t[3], t[4]/2+rr)
            for v in self.V:
                if v[4] == net: continue
                for L in (1, 2):
                    m = VB if tgt else B[L]
                    self._seg(m, v[0], v[1], v[0], v[1], v[2]/2+rr)
            for hx, hy in pl.HOLES:
                for L in (1, 2):
                    m = VB if tgt else B[L]
                    self._seg(m, hx, hy, hx, hy, 1.6+0.3+rr)
        e = 0.35 + w/2
        for L in (1, 2):
            B[L][self.X < e] = True; B[L][self.X > pl.W-e] = True
            B[L][self.Y < e] = True; B[L][self.Y > pl.H-e] = True
        VB[self.X < 0.7] = True; VB[self.X > pl.W-0.7] = True; VB[self.Y < 0.7] = True; VB[self.Y > pl.H-0.7] = True
        for (L, x0, y0, x1, y1) in self.forbid:
            sel = (self.X >= x0) & (self.X <= x1) & (self.Y >= y0) & (self.Y <= y1)
            if L in (1, 2): B[L][sel] = True
            VB[sel] = True
        return B, VB

    def route(self, net, w, src, dst, clr=0.2, viacost=60, botcost=1.6, turn=3, viad=0.6, forbid=()):
        """src/dst: list of (x,y,layer) points (each must be free or same-net copper)."""
        self.forbid = list(forbid)
        B, VB = self.masks(net, w, clr, viad)
        for (x, y, L) in list(src)+list(dst):  # free the terminal cells locally
            i, j = round(x/R), round(y/R)
            B[L][i-2:i+3, j-2:j+3] = False
        dirs = [(1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1), (0, -1), (1, -1)]
        goal = {(round(x/R), round(y/R), L) for x, y, L in dst}
        gx = sum(g[0] for g in goal)/len(goal); gy = sum(g[1] for g in goal)/len(goal)
        h = lambda i, j: math.hypot(i-gx, j-gy)*0.95
        pq = []; g = {}; par = {}
        for (x, y, L) in src:
            s = (round(x/R), round(y/R), L, -1)
            g[s] = 0; heapq.heappush(pq, (h(s[0], s[1]), 0, s))
        end = None; n = 0
        while pq:
            f, c, s = heapq.heappop(pq)
            if g.get(s, 1e18) < c: continue
            i, j, L, dk = s
            if (i, j, L) in goal: end = s; break
            n += 1
            if n > self.maxn: break
            lc = 1 if L == 1 else botcost
            for k, (di, dj) in enumerate(dirs):
                ni, nj = i+di, j+dj
                if not (0 <= ni < self.nx and 0 <= nj < self.ny) or B[L][ni, nj]: continue
                # diagonal: avoid corner cutting
                if di and dj and (B[L][ni, j] or B[L][i, nj]): continue
                nc = c + lc*(1.41421 if di and dj else 1) + (0 if dk in (-1, k) else turn)
                ns = (ni, nj, L, k)
                if nc < g.get(ns, 1e18): g[ns] = nc; par[ns] = s; heapq.heappush(pq, (nc+h(ni, nj), nc, ns))
            if not VB[i, j]:
                ns = (i, j, 3-L, -1); nc = c+viacost
                if not B[3-L][i, j] and nc < g.get(ns, 1e18): g[ns] = nc; par[ns] = s; heapq.heappush(pq, (nc+h(i, j), nc, ns))
        if not end: return None
        pts = []; s = end
        while s in par: pts.append(s); s = par[s]
        pts.append(s); pts.reverse()
        # to segments
        T = []; V = []; run = [pts[0]]
        for a in pts[1:]:
            if a[2] != run[-1][2]:
                V.append((a[0]*R, a[1]*R, viad, 0.3, net)); T += self._simp(run, net, w); run = [a]
            else: run.append(a)
        T += self._simp(run, net, w)
        return T, V

    def _simp(self, run, net, w):
        if len(run) < 2: return []
        out = [run[0]]
        for a, b in zip(run[1:], run[2:]+[None]):
            if b is None: out.append(a); break
            p = out[-1]
            if (a[0]-p[0])*(b[1]-a[1]) != (a[1]-p[1])*(b[0]-a[0]): out.append(a)
        L = run[0][2]
        return [(round(p[0]*R, 3), round(p[1]*R, 3), round(q[0]*R, 3), round(q[1]*R, 3), w, L, net) for p, q in zip(out, out[1:])]
