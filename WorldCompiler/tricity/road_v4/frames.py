"""Arc-length parameterised road frames (2D tangent/normal + Z), deterministic sampling.

A road is a horizontal centreline polyline (local ENU metres, EPSG:32643 world frame) plus a smooth Z profile.
Frames use the HORIZONTAL tangent and its left normal, so cross-sections stay level-axis and never twist on curves
(roads are not banked by the frame; cross-slope is applied explicitly by the profile).
Sampling: candidate stations every `base_step` metres of GLOBAL chainage (s0 + k*base_step), then greedy
simplification with a chord tolerance; chunk boundaries and caller-forced stations are always kept, so two chunks
generated independently share identical boundary geometry.
"""
import math
from typing import Callable, List, Sequence, Tuple

Pt = Tuple[float, float]


def cumulative(pts: Sequence[Pt]) -> List[float]:
    out = [0.0]
    for a, b in zip(pts, pts[1:]):
        out.append(out[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    return out


def dedupe(pts: Sequence[Pt], eps: float = 0.01) -> List[Pt]:
    out = [tuple(pts[0])]
    for p in pts[1:]:
        if math.hypot(p[0] - out[-1][0], p[1] - out[-1][1]) > eps:
            out.append(tuple(p))
    return out


def smooth_polyline(pts: Sequence[Pt], step: float = 2.0, iterations: int = 2) -> List[Pt]:
    """resample to `step` and apply a light Chaikin-free Laplacian smoothing that keeps the end points.
    OSM nodes are sparse; this removes kinks without moving the alignment more than a few cm."""
    pts = resample_xy(pts, step)
    for _ in range(iterations):
        q = [pts[0]]
        for i in range(1, len(pts) - 1):
            q.append(((pts[i - 1][0] + 2 * pts[i][0] + pts[i + 1][0]) / 4.0, (pts[i - 1][1] + 2 * pts[i][1] + pts[i + 1][1]) / 4.0))
        q.append(pts[-1])
        pts = q
    return pts


def resample_xy(pts: Sequence[Pt], step: float) -> List[Pt]:
    pts = dedupe(pts)
    cum = cumulative(pts)
    L = cum[-1]
    n = max(1, int(round(L / step)))
    return [point_at(pts, cum, L * k / n) for k in range(n + 1)]


def point_at(pts: Sequence[Pt], cum: Sequence[float], s: float) -> Pt:
    if s <= 0:
        return tuple(pts[0])
    if s >= cum[-1]:
        return tuple(pts[-1])
    lo, hi = 0, len(cum) - 1
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if cum[mid] <= s:
            lo = mid
        else:
            hi = mid
    a, b = pts[lo], pts[hi]
    t = (s - cum[lo]) / max(1e-12, cum[hi] - cum[lo])
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)


def tangent_at(pts: Sequence[Pt], cum: Sequence[float], s: float, h: float = 1.5) -> Pt:
    a = point_at(pts, cum, max(0.0, s - h))
    b = point_at(pts, cum, min(cum[-1], s + h))
    dx, dy = b[0] - a[0], b[1] - a[1]
    L = math.hypot(dx, dy) or 1.0
    return (dx / L, dy / L)


class RoadLine:
    """centreline + Z(s) + global chainage offset s0 (chainage of this line's first point within its road)."""

    def __init__(self, pts: Sequence[Pt], z_of_s: Callable[[float], float], s0: float = 0.0):
        self.pts = dedupe(pts)
        self.cum = cumulative(self.pts)
        self.length = self.cum[-1]
        self.z_of_s = z_of_s
        self.s0 = s0

    def frame(self, s_local: float):
        p = point_at(self.pts, self.cum, s_local)
        t = tangent_at(self.pts, self.cum, s_local)
        n = (-t[1], t[0])                      # left normal
        return p, t, n, self.z_of_s(s_local)

    def stations(self, base_step: float = 1.0, max_step: float = 10.0, tol: float = 0.01, forced: Sequence[float] = ()) -> List[float]:
        """local chainages to sample. Candidates on the GLOBAL grid (s0 + k*base_step) + forced + ends;
        keep a candidate if skipping it would make the chord deviate > tol (XY or Z) or exceed max_step."""
        g0 = math.ceil(self.s0 / base_step) * base_step - self.s0
        cand = [0.0]
        s = g0
        while s < self.length - 1e-6:
            if s > 1e-6:
                cand.append(s)
            s += base_step
        cand.append(self.length)
        cand = sorted(set([round(c, 6) for c in cand] + [round(f, 6) for f in forced if 0 <= f <= self.length]))
        forced_set = set(round(f, 6) for f in forced) | {0.0, round(self.length, 6)}
        P = {c: self.frame(c) for c in cand}
        keep = [cand[0]]
        i = 0
        while i < len(cand) - 1:
            j = i + 1
            best = j
            while j < len(cand):
                if cand[j] - cand[i] > max_step:
                    break
                a, b = P[cand[i]], P[cand[j]]
                ok = True
                for k in range(i + 1, j):
                    m = P[cand[k]]
                    f = (cand[k] - cand[i]) / (cand[j] - cand[i])
                    ex = a[0][0] + (b[0][0] - a[0][0]) * f - m[0][0]
                    ey = a[0][1] + (b[0][1] - a[0][1]) * f - m[0][1]
                    ez = a[3] + (b[3] - a[3]) * f - m[3]
                    if math.hypot(ex, ey) > tol or abs(ez) > tol:
                        ok = False
                        break
                if not ok:
                    break
                best = j
                if cand[j] in forced_set:
                    break
                j += 1
            keep.append(cand[best])
            i = best
        return keep
