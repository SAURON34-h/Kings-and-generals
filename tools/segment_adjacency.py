"""Spatial candidate discovery and geometric shared-border matching."""
from __future__ import annotations
from collections import defaultdict
from math import hypot, sqrt


def shared_border_pairs(provinces, precision, error_type, id_attr):
    scale = 10 ** precision
    tolerance = 32.0
    segments = []
    lengths = []
    for province in provinces:
        owner = getattr(province, id_attr)
        for ring in province.rings:
            pts = [(round(x * scale), round(y * scale)) for x, y in ring]
            for i, a in enumerate(pts):
                b = pts[(i + 1) % len(pts)]
                dx, dy = b[0] - a[0], b[1] - a[1]
                length = hypot(dx, dy)
                if length <= tolerance:
                    continue
                segments.append((owner, a, b, dx / length, dy / length, length))
                lengths.append(length)
    if not segments:
        return set()

    # Median-sized cells keep ordinary province edges local. Expanded bounds
    # ensure near-coincident slanted edges land in common candidate cells.
    ordered = sorted(lengths)
    cell = max(tolerance * 8.0, ordered[len(ordered) // 2] * 2.0)
    buckets = defaultdict(list)
    segment_bounds = []
    long_segments = []
    for index, (owner, a, b, ux, uy, length) in enumerate(segments):
        x0 = int((min(a[0], b[0]) - tolerance) // cell)
        x1 = int((max(a[0], b[0]) + tolerance) // cell)
        y0 = int((min(a[1], b[1]) - tolerance) // cell)
        y1 = int((max(a[1], b[1]) + tolerance) // cell)
        bounds = (min(a[0], b[0]) - tolerance,
                  max(a[0], b[0]) + tolerance,
                  min(a[1], b[1]) - tolerance,
                  max(a[1], b[1]) + tolerance)
        segment_bounds.append(bounds)
        if (x1 - x0 + 1) * (y1 - y0 + 1) > 4096:
            # Keep pathological long edges out of the grid, but never discard
            # their candidates: a dedicated bounding-box pass below compares
            # them against every segment and catches split-border matches.
            long_segments.append(index)
            continue
        for gx in range(x0, x1 + 1):
            for gy in range(y0, y1 + 1):
                buckets[(gx, gy)].append(index)

    candidates = set()
    for indices in buckets.values():
        unique = sorted(set(indices))
        for pos, first in enumerate(unique):
            owner_a, a, b, ux, uy, len_a = segments[first]
            for second in unique[pos + 1:]:
                if segments[second][0] != owner_a:
                    candidates.add((first, second))

    for long_index in long_segments:
        owner = segments[long_index][0]
        ax0, ax1, ay0, ay1 = segment_bounds[long_index]
        for other_index, other in enumerate(segments):
            if other_index == long_index or other[0] == owner:
                continue
            bx0, bx1, by0, by1 = segment_bounds[other_index]
            if ax1 >= bx0 and bx1 >= ax0 and ay1 >= by0 and by1 >= ay0:
                candidates.add((min(long_index, other_index),
                                max(long_index, other_index)))

    pairs = set()
    matched = [[] for _ in segments]
    for ia, ib in candidates:
        oa, a, b, ux, uy, la = segments[ia]
        ob, c, d, vx, vy, lb = segments[ib]
        # Direction must be parallel within the angular error implied by the
        # positional tolerance over the shorter segment.
        if abs(ux * vy - uy * vx) * min(la, lb) > tolerance * 2.0:
            continue
        # Both endpoints of each segment must lie near the other's line.
        if (abs((c[0]-a[0]) * uy - (c[1]-a[1]) * ux) > tolerance or
            abs((d[0]-a[0]) * uy - (d[1]-a[1]) * ux) > tolerance or
            abs((a[0]-c[0]) * vy - (a[1]-c[1]) * vx) > tolerance or
            abs((b[0]-c[0]) * vy - (b[1]-c[1]) * vx) > tolerance):
            continue
        # Project onto A's unit direction and require positive-length overlap.
        ta = sorted((a[0]*ux + a[1]*uy, b[0]*ux + b[1]*uy))
        tb = sorted((c[0]*ux + c[1]*uy, d[0]*ux + d[1]*uy))
        lo, hi = max(ta[0], tb[0]), min(ta[1], tb[1])
        if hi - lo <= tolerance:
            continue
        pairs.add((min(oa, ob), max(oa, ob)))
        # Non-manifold validation is intentionally exact: fuzzy matches are
        # used to recover independently rounded borders, but must not make
        # nearby distinct borders look like a three-owner junction.
        exact = (abs(ux*vy - uy*vx) * min(la, lb) <= 1.0 and
                 max(abs((c[0]-a[0])*uy - (c[1]-a[1])*ux),
                     abs((d[0]-a[0])*uy - (d[1]-a[1])*ux),
                     abs((a[0]-c[0])*vy - (a[1]-c[1])*vx),
                     abs((b[0]-c[0])*vy - (b[1]-c[1])*vx)) <= 1.0)
        if exact:
            matched[ia].append((lo, hi, ob))
            tb_a = sorted((a[0]*vx + a[1]*vy, b[0]*vx + b[1]*vy))
            tb_b = sorted((c[0]*vx + c[1]*vy, d[0]*vx + d[1]*vy))
            matched[ib].append((max(tb_b[0], tb_a[0]), min(tb_b[1], tb_a[1]), oa))

    # A segment may be split across multiple neighbours. Sweep partner
    # intervals along each base segment and reject only where two different
    # partner owners overlap the same positive-length portion.
    for intervals in matched:
        if len(intervals) < 2:
            continue
        events = []
        for lo, hi, owner in intervals:
            if hi - lo > tolerance:
                events.append((lo, 1, owner))
                events.append((hi, -1, owner))
        events.sort(key=lambda event: (event[0], event[1]))
        active = {}
        for position, kind, owner in events:
            if kind < 0:
                count = active.get(owner, 0) - 1
                if count > 0:
                    active[owner] = count
                else:
                    active.pop(owner, None)
            else:
                active[owner] = active.get(owner, 0) + 1
            if len(active) > 1:
                raise error_type("non-manifold shared border segment")
    return pairs
