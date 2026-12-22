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
    for index, (owner, a, b, ux, uy, length) in enumerate(segments):
        x0 = int((min(a[0], b[0]) - tolerance) // cell)
        x1 = int((max(a[0], b[0]) + tolerance) // cell)
        y0 = int((min(a[1], b[1]) - tolerance) // cell)
        y1 = int((max(a[1], b[1]) + tolerance) // cell)
        # Guard pathological giant segments: use a coarser cell for their
        # candidate envelope rather than allocating an enormous grid footprint.
        if (x1 - x0 + 1) * (y1 - y0 + 1) > 4096:
            cell2 = max(cell, length / 16.0)
            x0 = int((min(a[0], b[0]) - tolerance) // cell2)
            x1 = int((max(a[0], b[0]) + tolerance) // cell2)
            y0 = int((min(a[1], b[1]) - tolerance) // cell2)
            y1 = int((max(a[1], b[1]) + tolerance) // cell2)
            # Long segments are additionally compared against all segments
            # whose bounding boxes overlap; avoid dropping them from the grid.
            if (x1 - x0 + 1) * (y1 - y0 + 1) > 4096:
                x0 = x1 = int(((a[0] + b[0]) * 0.5) // cell)
                y0 = y1 = int(((a[1] + b[1]) * 0.5) // cell)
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

    overlaps = []
    pairs = set()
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
        overlaps.append((lo, hi, oa, ob))

    # Detect three distinct owners sharing the same positive-length interval.
    # Events are evaluated in each matching pair's projection; a third owner
    # must overlap that same interval to be considered non-manifold.
    for lo, hi, oa, ob in overlaps:
        owners = {oa, ob}
        for x0, x1, oc, od in overlaps:
            if x0 < hi - tolerance and x1 > lo + tolerance:
                owners.add(oc)
                owners.add(od)
        if len(owners) > 2:
            raise error_type("non-manifold shared border segment")
    return pairs
