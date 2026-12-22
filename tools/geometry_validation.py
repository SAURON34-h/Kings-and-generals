"""Bounded offline validation for positive-area polygon interior overlaps."""
from __future__ import annotations

from collections.abc import Iterable

Point = tuple[int, int]
Ring = tuple[Point, ...]
MAX_CANDIDATE_PAIRS = 8_000_000


def _cross(a: Point, b: Point, c: Point) -> int:
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def _proper_cross(a: Point, b: Point, c: Point, d: Point) -> bool:
    ab_c, ab_d = _cross(a, b, c), _cross(a, b, d)
    cd_a, cd_b = _cross(c, d, a), _cross(c, d, b)
    return ((ab_c > 0 and ab_d < 0) or (ab_c < 0 and ab_d > 0)) and (
        (cd_a > 0 and cd_b < 0) or (cd_a < 0 and cd_b > 0)
    )


def _strictly_inside(point: Point, ring: Ring) -> bool:
    x, y = point
    inside = False
    for index, first in enumerate(ring):
        second = ring[(index + 1) % len(ring)]
        if _cross(first, second, point) == 0 and (
            min(first[0], second[0]) <= x <= max(first[0], second[0])
            and min(first[1], second[1]) <= y <= max(first[1], second[1])
        ):
            return False
        if (first[1] > y) != (second[1] > y):
            intersection_x = first[0] + (y - first[1]) * (
                second[0] - first[0]
            ) / (second[1] - first[1])
            if intersection_x > x:
                inside = not inside
    return inside


def _same_boundary(first: Ring, second: Ring) -> bool:
    if len(first) != len(second):
        return False
    def canonical(ring: Ring):
        variants = []
        for sequence in (ring, tuple(reversed(ring))):
            minimum = min(range(len(sequence)), key=sequence.__getitem__)
            variants.append(sequence[minimum:] + sequence[:minimum])
        return min(variants)
    return canonical(first) == canonical(second)


def _interiors_overlap(first: Ring, second: Ring) -> bool:
    a_min_x = min(point[0] for point in first)
    a_max_x = max(point[0] for point in first)
    a_min_y = min(point[1] for point in first)
    a_max_y = max(point[1] for point in first)
    b_min_x = min(point[0] for point in second)
    b_max_x = max(point[0] for point in second)
    b_min_y = min(point[1] for point in second)
    b_max_y = max(point[1] for point in second)
    if (a_max_x <= b_min_x or b_max_x <= a_min_x or
            a_max_y <= b_min_y or b_max_y <= a_min_y):
        return False
    if _same_boundary(first, second):
        return True
    for i, a in enumerate(first):
        b = first[(i + 1) % len(first)]
        for j, c in enumerate(second):
            d = second[(j + 1) % len(second)]
            if _proper_cross(a, b, c, d):
                return True
    return (any(_strictly_inside(point, second) for point in first) or
            any(_strictly_inside(point, first) for point in second))


def reject_overlapping_interiors(
    polygons: Iterable[tuple[int, Ring]],
    *,
    scale: int,
    error_type: type[Exception],
) -> None:
    """Reject positive-area overlaps using an X-sweep broad phase.

    Boundary-only contact is allowed. Candidate comparisons are bounded so
    adversarial global bounding boxes cannot turn offline compilation into an
    unbounded quadratic operation.
    """
    entries = []
    for province_id, points in polygons:
        ring = tuple((round(x * scale), round(y * scale)) for x, y in points)
        entries.append((min(p[0] for p in ring), max(p[0] for p in ring),
                        min(p[1] for p in ring), max(p[1] for p in ring),
                        province_id, ring))
    entries.sort(key=lambda item: (item[0], item[2], item[4]))
    active = []
    comparisons = 0
    for current in entries:
        min_x, max_x, min_y, max_y, province_id, ring = current
        active = [item for item in active if item[1] > min_x]
        for other in active:
            if other[3] <= min_y or max_y <= other[2]:
                continue
            comparisons += 1
            if comparisons > MAX_CANDIDATE_PAIRS:
                raise error_type(
                    "overlap validation exceeded its candidate-pair safety limit; "
                    "split the source into spatially localized compilation batches"
                )
            if _interiors_overlap(ring, other[5]):
                raise error_type(
                    f"province {province_id} has positive-area interior overlap "
                    f"with province {other[4]}"
                )
        active.append(current)
