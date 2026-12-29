# -*- coding: utf-8 -*-
"""Tiny 2-layer grid maze router used by build_pcb.py (numpy + heapq only).

Grid 0.25 mm.  Every net is routed with A* on a 2-layer grid; tracks and vias
are stamped into occupancy maps so that later nets keep clearance.
"""
import heapq
import math
import numpy as np

GRID = 0.25
CLR = 0.22          # copper clearance used by the router
EDGE = 0.75         # min distance from track centre to board edge
VIA_R = 0.3         # via pad radius (0.6 mm via)
MAX_HW = 0.3        # widest track half width (0.6 mm)


class Router:
    def __init__(self, bw, bh, br, pads):
        self.bw, self.bh, self.br = bw, bh, br
        self.nx = int(round(bw / GRID)) + 1
        self.ny = int(round(bh / GRID)) + 1
        self.xs = np.arange(self.nx) * GRID
        self.ys = np.arange(self.ny) * GRID
        X, Y = np.meshgrid(self.xs, self.ys)
        self.X, self.Y = X, Y
        # valid board area (rounded rect inset by EDGE)
        m = EDGE
        r = max(br - m, 0.01)
        x0, x1, y0, y1 = m, bw - m, m, bh - m
        cx = np.clip(X, x0 + r, x1 - r)
        cy = np.clip(Y, y0 + r, y1 - r)
        inside = ((X - cx) ** 2 + (Y - cy) ** 2 <= r * r + 1e-9) & (X >= x0) & (X <= x1) & (Y >= y0) & (Y <= y1)
        self.valid = inside
        self.pads = pads
        # occupancy stamped by placed copper: radius = hw + CLR + MAX_HW  (tracks)
        self.trk = {"F": np.zeros(X.shape, bool), "B": np.zeros(X.shape, bool)}
        self.via = np.zeros(X.shape, bool)
        # pad arrays
        self.pnet = [p["net"] for p in pads]
        self.px = np.array([p["x"] for p in pads])
        self.py = np.array([p["y"] for p in pads])
        self.pr = np.array([p["r"] for p in pads])
        self.pF = np.array([p["F"] for p in pads])
        self.pB = np.array([p["B"] for p in pads])

    # ------------------------------------------------------------ helpers
    def _disc(self, x, y, r):
        ix0 = max(int(math.floor((x - r) / GRID)), 0)
        ix1 = min(int(math.ceil((x + r) / GRID)), self.nx - 1)
        iy0 = max(int(math.floor((y - r) / GRID)), 0)
        iy1 = min(int(math.ceil((y + r) / GRID)), self.ny - 1)
        if ix1 < ix0 or iy1 < iy0:
            return None
        dx = self.X[iy0:iy1 + 1, ix0:ix1 + 1] - x
        dy = self.Y[iy0:iy1 + 1, ix0:ix1 + 1] - y
        return (slice(iy0, iy1 + 1), slice(ix0, ix1 + 1)), (dx * dx + dy * dy <= r * r + 1e-9)

    def _stamp(self, arr, x, y, r):
        d = self._disc(x, y, r)
        if d:
            sl, mask = d
            arr[sl] |= mask

    def _stamp_seg(self, arr, x1, y1, x2, y2, r):
        L = math.hypot(x2 - x1, y2 - y1)
        n = max(int(math.ceil(L / (GRID * 0.5))), 1)
        for i in range(n + 1):
            t = i / n
            self._stamp(arr, x1 + (x2 - x1) * t, y1 + (y2 - y1) * t, r)

    def _pad_block(self, layer, exclude_nets, hw, pad_extra=0.0):
        """Cells blocked by pads whose net is not in exclude_nets."""
        blk = np.zeros(self.X.shape, bool)
        sel = self.pF if layer == "F" else self.pB
        for i in range(len(self.pads)):
            if not sel[i] or self.pnet[i] in exclude_nets:
                continue
            d = self._disc(self.px[i], self.py[i], self.pr[i] + CLR + hw + pad_extra + 0.04)
            if d:
                blk[d[0]] |= d[1]
        return blk

    def _nearest_free(self, x, y, free, radius):
        ix0 = max(int(round(x / GRID)) - int(math.ceil(radius / GRID)), 0)
        ix1 = min(int(round(x / GRID)) + int(math.ceil(radius / GRID)), self.nx - 1)
        iy0 = max(int(round(y / GRID)) - int(math.ceil(radius / GRID)), 0)
        iy1 = min(int(round(y / GRID)) + int(math.ceil(radius / GRID)), self.ny - 1)
        best = None
        bd = 1e9
        for iy in range(iy0, iy1 + 1):
            for ix in range(ix0, ix1 + 1):
                if free[iy, ix]:
                    dd = (self.xs[ix] - x) ** 2 + (self.ys[iy] - y) ** 2
                    if dd <= radius * radius + 1e-9 and dd < bd:
                        bd = dd
                        best = (iy, ix)
        return best

    # ------------------------------------------------------------ routing
    def route(self, net, width, pairs, via_cost=26.0, b_penalty=0.0):
        """Route a list of (x1,y1,x2,y2) pairs for one net.  Returns (tracks, vias)."""
        hw = width / 2.0
        own = {net}
        blocked = {}
        for layer in ("F", "B"):
            b = self._pad_block(layer, own, hw) | self.trk[layer] | (~self.valid)
            blocked[layer] = b
        # vias: never on any pad, never where either layer is occupied
        vblk = self._pad_block("F", set(), VIA_R) | self._pad_block("B", set(), VIA_R) | self.trk["F"] | self.trk["B"] | (~self.valid)
        out_tracks, out_vias = [], []
        # route the pairs one by one; own-net copper is free to cross
        for pair in pairs:
            x1, y1, x2, y2 = pair[:4]
            l1 = pair[4] if len(pair) > 4 else "FB"
            l2 = pair[5] if len(pair) > 5 else "FB"
            if len(l2) == 1 and l2 in l1:
                l1 = l2 + l1.replace(l2, "")
            if len(l1) == 1 and l1 in l2:
                l2 = l1 + l2.replace(l1, "")
            s = g = None
            for ch in l1:
                s = self._nearest_free(x1, y1, ~blocked[ch], 1.0)
                if s is not None:
                    break
            for ch in l2:
                g = self._nearest_free(x2, y2, ~blocked[ch], 1.0)
                if g is not None:
                    break
            if s is None or g is None:
                raise RuntimeError("no free cell near pad for net %s: %s -> %s" % (net, (x1, y1), (x2, y2)))
            path = self._astar(blocked, vblk, s, g, l1, l2, via_cost, b_penalty)
            if path is None:
                raise RuntimeError("failed to route net %s: %s -> %s" % (net, (x1, y1), (x2, y2)))
            segs, vias = self._emit(net, width, path, (x1, y1), (x2, y2))
            out_tracks.extend(segs)
            out_vias.extend(vias)
            # stamp new copper so that later nets keep clearance
            for (layer, ax, ay, bx, by) in segs:
                self._stamp_seg(self.trk[layer], ax, ay, bx, by, hw + CLR + MAX_HW + 0.02)
            for (vx, vy) in vias:
                self._stamp(self.trk["F"], vx, vy, VIA_R + CLR + MAX_HW + 0.02)
                self._stamp(self.trk["B"], vx, vy, VIA_R + CLR + MAX_HW + 0.02)
                d = self._disc(vx, vy, VIA_R + CLR + MAX_HW + 0.04)
                if d:
                    vblk[d[0]] |= d[1]
        return out_tracks, out_vias

    def _astar(self, blocked, vblk, s, g, l1, l2, via_cost, b_penalty):
        nx, ny = self.nx, self.ny
        gx, gy = g[1], g[0]
        # start on the layer(s) where the start pad exists and the cell is free
        starts = []
        for li, layer in enumerate(("F", "B")):
            if layer in l1 and not blocked[layer][s[0], s[1]]:
                starts.append((li, s[0], s[1]))
        goals = {}
        for li, layer in enumerate(("F", "B")):
            if layer in l2 and not blocked[layer][g[0], g[1]]:
                goals[(li, g[0], g[1])] = True
        if not starts or not goals:
            return None
        INF = 1e18
        dist = {}
        prev = {}
        pq = []
        for st in starts:
            li, iy, ix = st
            h = math.hypot(ix - gx, iy - gy)
            dist[st] = 0.0
            heapq.heappush(pq, (h, 0.0, st))
        goal_state = None
        nb = [(-1, 0, 1.0), (1, 0, 1.0), (0, -1, 1.0), (0, 1, 1.0),
              (-1, -1, 1.4142), (-1, 1, 1.4142), (1, -1, 1.4142), (1, 1, 1.4142)]
        while pq:
            f, d, st = heapq.heappop(pq)
            if d > dist.get(st, INF) + 1e-9:
                continue
            if st in goals:
                goal_state = st
                break
            li, iy, ix = st
            layer = "F" if li == 0 else "B"
            blk = blocked[layer]
            # moves
            for dy, dx, c in nb:
                jy, jx = iy + dy, ix + dx
                if jy < 0 or jx < 0 or jy >= ny or jx >= nx or blk[jy, jx]:
                    continue
                if dy and dx:
                    if blk[iy + dy, ix] or blk[iy, ix + dx]:
                        continue
                nd = d + c + (b_penalty if layer == "B" else 0.0)
                ns = (li, jy, jx)
                if nd < dist.get(ns, INF):
                    dist[ns] = nd
                    prev[ns] = st
                    h = math.hypot(jx - gx, jy - gy)
                    heapq.heappush(pq, (nd + h, nd, ns))
            # via to the other layer
            ol = 1 - li
            olayer = "F" if ol == 0 else "B"
            if not vblk[iy, ix] and not blocked[olayer][iy, ix]:
                nd = d + via_cost
                ns = (ol, iy, ix)
                if nd < dist.get(ns, INF):
                    dist[ns] = nd
                    prev[ns] = st
                    h = math.hypot(ix - gx, iy - gy)
                    heapq.heappush(pq, (nd + h, nd, ns))
        if goal_state is None:
            return None
        path = []
        cur = goal_state
        while cur is not None:
            path.append(cur)
            cur = prev.get(cur)
        path.reverse()
        return path

    def _emit(self, net, width, path, p1, p2):
        xs, ys = self.xs, self.ys
        tracks, vias = [], []
        # split path into runs of constant layer
        runs = []
        cur_layer = path[0][0]
        cur = []
        for (li, iy, ix) in path:
            if li != cur_layer:
                runs.append((cur_layer, cur))
                cur_layer = li
                cur = [(iy, ix)]
            else:
                cur.append((iy, ix))
        runs.append((cur_layer, cur))
        for li, cells in runs:
            layer = "F" if li == 0 else "B"
            pts = [(xs[ix], ys[iy]) for (iy, ix) in cells]
            # compress collinear points
            comp = [pts[0]]
            for i in range(1, len(pts) - 1):
                ax, ay = comp[-1]
                bx, by = pts[i]
                cx, cy = pts[i + 1]
                if abs((bx - ax) * (cy - by) - (by - ay) * (cx - bx)) > 1e-9:
                    comp.append(pts[i])
            if len(pts) > 1:
                comp.append(pts[-1])
            for a, b in zip(comp, comp[1:]):
                tracks.append((layer, a[0], a[1], b[0], b[1]))
        # connect pad centres to the first/last cell
        li0, iy0, ix0 = path[0]
        li1, iy1, ix1 = path[-1]
        l0 = "F" if li0 == 0 else "B"
        l1 = "F" if li1 == 0 else "B"
        sx, sy = xs[ix0], ys[iy0]
        ex, ey = xs[ix1], ys[iy1]
        if math.hypot(sx - p1[0], sy - p1[1]) > 1e-6:
            tracks.insert(0, (l0, p1[0], p1[1], sx, sy))
        if math.hypot(ex - p2[0], ey - p2[1]) > 1e-6:
            tracks.append((l1, ex, ey, p2[0], p2[1]))
        # vias at layer transitions
        for k in range(1, len(path)):
            if path[k][0] != path[k - 1][0]:
                _, iy, ix = path[k]
                vias.append((xs[ix], ys[iy]))
        # drop zero length
        tracks = [t for t in tracks if math.hypot(t[3] - t[1], t[4] - t[2]) > 1e-6]
        return tracks, vias
