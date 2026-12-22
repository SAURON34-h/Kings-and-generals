#!/usr/bin/env python3
"""Offline GeoJSON-to-STGMAP01 compiler. Python is not a runtime dependency."""
from __future__ import annotations
import argparse, json, math, os, struct, sys, tempfile
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from geometry_validation import reject_overlapping_interiors

MAGIC = b"STGMAP01"
VERSION = 1
MAX_ELEMENTS = 4_000_000
U16_MAX = 0xFFFF
U32_MAX = 0xFFFFFFFF
HEADER = struct.Struct("<8sHHIIIIII")
PROVINCE = struct.Struct("<IIIHHI")
TERRAIN = struct.Struct("<HHhHI")
SHAPE = struct.Struct("<IIHH")
RING = struct.Struct("<III")
VERTEX = struct.Struct("<ff")


class MapCompileError(ValueError):
    """Source map data cannot be represented safely."""


@dataclass(frozen=True)
class Province:
    province_id: int
    owner_id: int
    terrain_id: int
    flags: int
    rings: tuple[tuple[tuple[float, float], ...], ...]


def _integer(value: Any, name: str, minimum: int, maximum: int) -> int:
    if isinstance(value, bool) or not isinstance(value, int):
        raise MapCompileError(f"{name} must be an integer")
    if value < minimum or value > maximum:
        raise MapCompileError(f"{name} must be in range [{minimum}, {maximum}]")
    return value


def _rgba(value: Any) -> int:
    if isinstance(value, str):
        text = value.strip()
        if text.startswith("#"):
            text = text[1:]
        elif text.lower().startswith("0x"):
            text = text[2:]
        if len(text) != 8:
            raise MapCompileError("terrain rgba strings must be RRGGBBAA or #RRGGBBAA")
        try:
            value = int(text, 16)
        except ValueError as error:
            raise MapCompileError(f"invalid terrain rgba value: {value!r}") from error
    return _integer(value, "terrain rgba", 0, U32_MAX)


def load_terrains(path: Path) -> list[dict[str, int]]:
    try:
        document = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise MapCompileError(f"could not read terrain definitions: {error}") from error
    entries = document.get("terrains") if isinstance(document, dict) else document
    if not isinstance(entries, list) or not entries:
        raise MapCompileError("terrain file must contain a non-empty terrains array")
    terrains: list[dict[str, int]] = []
    seen: set[int] = set()
    for index, entry in enumerate(entries):
        if not isinstance(entry, dict):
            raise MapCompileError(f"terrain entry {index} must be an object")
        terrain_id = _integer(entry.get("id"), f"terrain[{index}].id", 0, U16_MAX)
        if terrain_id in seen:
            raise MapCompileError(f"duplicate terrain id {terrain_id}")
        seen.add(terrain_id)
        terrains.append({
            "id": terrain_id,
            "movement_cost": _integer(entry.get("movement_cost", 100),
                                       f"terrain[{index}].movement_cost", 0, U16_MAX),
            "elevation": _integer(entry.get("elevation", 0),
                                  f"terrain[{index}].elevation", -32768, 32767),
            "flags": _integer(entry.get("flags", 0),
                              f"terrain[{index}].flags", 0, U16_MAX),
            "rgba": _rgba(entry.get("rgba", "808080FF")),
        })
    terrains.sort(key=lambda item: item["id"])
    if len(terrains) > U16_MAX + 1:
        raise MapCompileError("too many terrain definitions")
    return terrains


def _point(raw: Any, feature_number: int, coordinate_number: int) -> tuple[float, float]:
    if not isinstance(raw, (list, tuple)) or len(raw) < 2:
        raise MapCompileError(
            f"feature {feature_number}: coordinate {coordinate_number} must contain x and y")
    x, y = raw[0], raw[1]
    if (isinstance(x, bool) or isinstance(y, bool) or
            not isinstance(x, (int, float)) or not isinstance(y, (int, float))):
        raise MapCompileError(f"feature {feature_number}: coordinates must be numeric")
    x, y = float(x), float(y)
    if not math.isfinite(x) or not math.isfinite(y):
        raise MapCompileError(f"feature {feature_number}: coordinates must be finite")
    try:
        VERTEX.pack(x, y)
    except (OverflowError, struct.error) as error:
        raise MapCompileError(f"feature {feature_number}: coordinate exceeds float32 range") from error
    return x, y



def _orientation(a: tuple[int, int], b: tuple[int, int],
                 c: tuple[int, int]) -> int:
    value = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    return (value > 0) - (value < 0)


def _on_segment(a: tuple[int, int], b: tuple[int, int],
                p: tuple[int, int]) -> bool:
    return (min(a[0], b[0]) <= p[0] <= max(a[0], b[0]) and
            min(a[1], b[1]) <= p[1] <= max(a[1], b[1]))


def _segments_intersect(a: tuple[int, int], b: tuple[int, int],
                        c: tuple[int, int], d: tuple[int, int]) -> bool:
    o1, o2 = _orientation(a, b, c), _orientation(a, b, d)
    o3, o4 = _orientation(c, d, a), _orientation(c, d, b)
    if o1 != o2 and o3 != o4:
        return True
    return ((o1 == 0 and _on_segment(a, b, c)) or
            (o2 == 0 and _on_segment(a, b, d)) or
            (o3 == 0 and _on_segment(c, d, a)) or
            (o4 == 0 and _on_segment(c, d, b)))


def _validate_simple_ring(snapped: list[tuple[int, int]], feature_number: int) -> None:
    if len(set(snapped)) != len(snapped):
        raise MapCompileError(
            f"feature {feature_number}: ring contains a repeated vertex")
    count = len(snapped)
    # Sweep segment bounding boxes in X before exact intersection tests. This
    # avoids the previous all-pairs scan on detailed but spatially sparse rings.
    edges = []
    for index, first in enumerate(snapped):
        second = snapped[(index + 1) % count]
        edges.append((min(first[0], second[0]), max(first[0], second[0]),
                      min(first[1], second[1]), max(first[1], second[1]),
                      index, first, second))
    edges.sort(key=lambda edge: (edge[0], edge[2], edge[4]))
    active = []
    for min_x, max_x, min_y, max_y, index, first, second in edges:
        active = [edge for edge in active if edge[1] >= min_x]
        for other in active:
            other_min_y, other_max_y, other_index = other[2], other[3], other[4]
            if other_max_y < min_y or max_y < other_min_y:
                continue
            if (abs(index - other_index) == 1 or
                    {index, other_index} == {0, count - 1}):
                continue
            if _segments_intersect(first, second, other[5], other[6]):
                raise MapCompileError(
                    f"feature {feature_number}: polygon ring self-intersects")
        active.append((min_x, max_x, min_y, max_y, index, first, second))


def _parse_ring(raw: Any, feature_number: int, precision_scale: int):
    if not isinstance(raw, list):
        raise MapCompileError(f"feature {feature_number}: polygon ring must be an array")
    points = [_point(value, feature_number, index) for index, value in enumerate(raw)]
    if len(points) >= 2:
        first = (round(points[0][0] * precision_scale),
                 round(points[0][1] * precision_scale))
        last = (round(points[-1][0] * precision_scale),
                round(points[-1][1] * precision_scale))
        if first == last:
            points.pop()
    if len(points) < 3:
        raise MapCompileError(f"feature {feature_number}: polygon ring needs at least 3 points")
    snapped_points = [(round(x * precision_scale), round(y * precision_scale))
                      for x, y in points]
    if len(set(snapped_points)) < 3:
        raise MapCompileError(f"feature {feature_number}: ring collapses at selected precision")
    _validate_simple_ring(snapped_points, feature_number)
    # The binary format stores IEEE-754 float32 coordinates. Reject distinct
    # source points that collapse to the same runtime vertex after conversion.
    float32_points = tuple(
        (struct.unpack("<f", struct.pack("<f", x))[0],
         struct.unpack("<f", struct.pack("<f", y))[0])
        for x, y in points
    )
    if len(set(float32_points)) != len(float32_points):
        raise MapCompileError(
            f"feature {feature_number}: repeated vertex after float32 conversion")
    points = list(float32_points)
    area_twice = sum(
        points[i][0] * points[(i + 1) % len(points)][1] -
        points[(i + 1) % len(points)][0] * points[i][1]
        for i in range(len(points))
    )
    if not math.isfinite(area_twice) or abs(area_twice) <= 1.0e-12:
        raise MapCompileError(f"feature {feature_number}: polygon ring has zero area")
    return tuple(points)


def _feature_province(feature: Any, feature_number: int, precision_scale: int) -> Province:
    if not isinstance(feature, dict) or feature.get("type") != "Feature":
        raise MapCompileError(f"feature {feature_number} is not a GeoJSON Feature")
    properties, geometry = feature.get("properties"), feature.get("geometry")
    if not isinstance(properties, dict) or not isinstance(geometry, dict):
        raise MapCompileError(f"feature {feature_number} needs properties and geometry objects")
    raw_id = properties.get("province_id", properties.get("id", feature.get("id")))
    province_id = _integer(raw_id, f"feature {feature_number} province_id", 0, U32_MAX)
    owner_id = _integer(properties.get("owner_id", 0),
                         f"province {province_id} owner_id", 0, U32_MAX)
    terrain_value = properties.get("terrain_id", properties.get("terrain"))
    terrain_id = _integer(terrain_value, f"province {province_id} terrain_id", 0, U16_MAX)
    flags = _integer(properties.get("flags", 0),
                     f"province {province_id} flags", 0, U32_MAX)
    geometry_type, coordinates = geometry.get("type"), geometry.get("coordinates")
    if geometry_type == "Polygon":
        polygons = [coordinates]
    elif geometry_type == "MultiPolygon":
        polygons = coordinates
    else:
        raise MapCompileError(
            f"province {province_id}: only Polygon and MultiPolygon are supported")
    if not isinstance(polygons, list) or not polygons:
        raise MapCompileError(f"province {province_id}: geometry has no polygons")
    rings = []
    for polygon_index, polygon in enumerate(polygons):
        if not isinstance(polygon, list) or not polygon:
            raise MapCompileError(f"province {province_id}: polygon {polygon_index} is empty")
        if len(polygon) != 1:
            raise MapCompileError(
                f"province {province_id}: polygon holes are not supported by the current renderer")
        rings.append(_parse_ring(polygon[0], feature_number, precision_scale))
    if len(rings) > U16_MAX:
        raise MapCompileError(f"province {province_id}: too many disconnected polygon parts")
    return Province(province_id, owner_id, terrain_id, flags, tuple(rings))


def load_provinces(path: Path, precision: int) -> list[Province]:
    try:
        document = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise MapCompileError(f"could not read GeoJSON source: {error}") from error
    if not isinstance(document, dict) or document.get("type") != "FeatureCollection":
        raise MapCompileError("input must be a GeoJSON FeatureCollection")
    features = document.get("features")
    if not isinstance(features, list) or not features:
        raise MapCompileError("FeatureCollection must contain at least one feature")
    if len(features) > MAX_ELEMENTS:
        raise MapCompileError(f"province count exceeds engine limit of {MAX_ELEMENTS:,}")
    scale = 10 ** precision
    provinces = [_feature_province(feature, i, scale) for i, feature in enumerate(features)]
    provinces.sort(key=lambda province: province.province_id)
    if [p.province_id for p in provinces] != list(range(len(provinces))):
        raise MapCompileError(
            "province_id values must be unique and dense from 0 to province_count - 1; "
            "keep a permanent ID registry and append new IDs rather than renumbering old provinces")
    reject_overlapping_interiors(
        ((province.province_id, ring)
         for province in provinces for ring in province.rings),
        scale=precision_scale, error_type=MapCompileError)
    return provinces


def derive_adjacency(provinces: list[Province], precision: int) -> list[list[int]]:
    """Find neighbours from collinear border overlaps with a tiny snap tolerance.

    Integer-snapped endpoints can land a few units apart after independent
    rounding of slanted shared borders. Quantized unit directions and normal
    offsets group those nearly coincident supporting lines; the interval sweep
    still requires a positive shared length greater than the tolerance.
    """
    from math import hypot

    scale = 10 ** precision
    direction_scale = 5_000_000
    line_tolerance = 32.0  # snapped coordinate units (16e-6 at precision 6)
    line_events: dict[tuple[int, int, int], dict[float, tuple[list[int], list[int]]]] = {}
    for province in provinces:
        for ring in province.rings:
            snapped = [(round(x * scale), round(y * scale)) for x, y in ring]
            for index, first in enumerate(snapped):
                second = snapped[(index + 1) % len(snapped)]
                dx, dy = second[0] - first[0], second[1] - first[1]
                length = hypot(dx, dy)
                if length == 0.0:
                    continue
                ux, uy = dx / length, dy / length
                if ux < 0.0 or (abs(ux) < 1.0e-15 and uy < 0.0):
                    ux, uy = -ux, -uy
                qx, qy = round(ux * direction_scale), round(uy * direction_scale)
                offset = (-qy * first[0] + qx * first[1]) / direction_scale
                line_key = (qx, qy, round(offset / line_tolerance))
                t0 = (qx * first[0] + qy * first[1]) / direction_scale
                t1 = (qx * second[0] + qy * second[1]) / direction_scale
                low, high = sorted((t0, t1))
                events = line_events.setdefault(line_key, {})
                if low not in events:
                    events[low] = ([], [])
                if high not in events:
                    events[high] = ([], [])
                events[low][0].append(province.province_id)
                events[high][1].append(province.province_id)

    neighbours = [set() for _ in provinces]
    for events in line_events.values():
        positions = sorted(events)
        active: dict[int, int] = {}
        for position_index, position in enumerate(positions[:-1]):
            starts, ends = events[position]
            for owner in ends:
                remaining = active.get(owner, 0) - 1
                if remaining > 0:
                    active[owner] = remaining
                else:
                    active.pop(owner, None)
            for owner in starts:
                active[owner] = active.get(owner, 0) + 1
            if positions[position_index + 1] - position <= line_tolerance or len(active) < 2:
                continue
            owners = sorted(active)
            if len(owners) > 2:
                raise MapCompileError(
                    "non-manifold border: an overlapping segment belongs to more than two provinces")
            first, second = owners
            neighbours[first].add(second)
            neighbours[second].add(first)

    result = []
    for province_id, entries in enumerate(neighbours):
        ordered = sorted(entries)
        if len(ordered) > U16_MAX:
            raise MapCompileError(
                f"province {province_id} exceeds the STGMAP01 neighbour-count limit")
        result.append(ordered)
    return result

def compile_map(provinces: list[Province], terrains: list[dict[str, int]],
                precision: int = 6) -> bytes:
    if not provinces:
        raise MapCompileError("cannot compile an empty map")
    if not terrains:
        raise MapCompileError("at least one terrain definition is required")
    terrain_ids = {terrain["id"] for terrain in terrains}
    for province in provinces:
        if province.terrain_id not in terrain_ids:
            raise MapCompileError(
                f"province {province.province_id} references missing terrain {province.terrain_id}")
    adjacency_lists = derive_adjacency(provinces, precision)
    adjacency_flat, province_records = [], []
    shapes, rings, vertices = [], [], []
    ring_offset = 0
    for province, neighbours in zip(provinces, adjacency_lists, strict=True):
        adjacency_offset = len(adjacency_flat)
        adjacency_flat.extend(neighbours)
        province_records.append((
            province.province_id, province.owner_id, adjacency_offset,
            len(neighbours), province.terrain_id, province.flags
        ))
        first_ring = ring_offset
        for points in province.rings:
            if len(vertices) + len(points) > MAX_ELEMENTS:
                raise MapCompileError(f"vertex count exceeds {MAX_ELEMENTS:,}")
            rings.append((len(vertices), len(points), 0))
            vertices.extend(points)
            ring_offset += 1
        shapes.append((province.province_id, first_ring, ring_offset - first_ring, 0))
    if len(adjacency_flat) > MAX_ELEMENTS or len(rings) > MAX_ELEMENTS:
        raise MapCompileError("map exceeds an STGMAP01 element-count limit")
    output = bytearray(HEADER.pack(
        MAGIC, VERSION, 0, len(provinces), len(adjacency_flat),
        len(terrains), len(shapes), len(rings), len(vertices)
    ))
    for item in province_records:
        output.extend(PROVINCE.pack(*item))
    for neighbour in adjacency_flat:
        output.extend(struct.pack("<I", neighbour))
    for terrain in terrains:
        output.extend(TERRAIN.pack(
            terrain["id"], terrain["movement_cost"], terrain["elevation"],
            terrain["flags"], terrain["rgba"]
        ))
    for shape in shapes:
        output.extend(SHAPE.pack(*shape))
    for ring in rings:
        output.extend(RING.pack(*ring))
    for point in vertices:
        output.extend(VERTEX.pack(*point))
    return bytes(output)


def compile_files(geojson_path: Path, terrain_path: Path, output_path: Path,
                  precision: int = 6) -> dict[str, int]:
    terrains = load_terrains(terrain_path)
    provinces = load_provinces(geojson_path, precision)
    data = compile_map(provinces, terrains, precision)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    temporary_path = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="wb", dir=output_path.parent, prefix=output_path.name + ".",
            suffix=".tmp", delete=False
        ) as temporary:
            temporary.write(data)
            temporary.flush()
            os.fsync(temporary.fileno())
            temporary_path = Path(temporary.name)
        temporary_path.replace(output_path)
    finally:
        if temporary_path is not None and temporary_path.exists():
            temporary_path.unlink()
    return {"provinces": len(provinces), "terrains": len(terrains), "bytes": len(data)}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Compile GeoJSON provinces into a Strategos STGMAP01 asset.")
    parser.add_argument("--input", required=True, type=Path, help="GeoJSON FeatureCollection")
    parser.add_argument("--terrains", required=True, type=Path, help="terrain definitions JSON")
    parser.add_argument("--output", required=True, type=Path, help="output .stgmap file")
    parser.add_argument("--precision", type=int, default=6,
                        help="decimal precision for matching shared edges (default: 6)")
    arguments = parser.parse_args(argv)
    if not 0 <= arguments.precision <= 9:
        parser.error("--precision must be between 0 and 9")
    try:
        summary = compile_files(
            arguments.input, arguments.terrains, arguments.output, arguments.precision)
    except MapCompileError as error:
        print(f"map compiler error: {error}", file=sys.stderr)
        return 2
    except OSError as error:
        print(f"map compiler I/O error: {error}", file=sys.stderr)
        return 2
    print(
        f"Compiled {summary['provinces']:,} provinces and "
        f"{summary['terrains']:,} terrain definitions "
        f"({summary['bytes']:,} bytes) to {arguments.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
