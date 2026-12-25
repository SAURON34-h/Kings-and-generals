#!/usr/bin/env python3
"""Generate a deterministic Province-only STGLYR01 catalog for an STGMAP02 package."""
from __future__ import annotations

import argparse
import hashlib
import struct
from pathlib import Path

HEADER = struct.Struct("<8sHHIIIIIHHIHHIHHIIII")
RECORD = struct.Struct("<BBHHHHIIHH32s10s")
MAX_CATALOG_BYTES = 64 * 1024
MAX_PROVINCE_PAYLOAD_BYTES = 8 * 1024 * 1024
MAP_SET_ID = "synthetic-fixtures"
ERA_MAP_ID = "organic-200-v1"
COORDINATE_REFERENCE_ID = "local-planar-v1"


class CatalogError(ValueError):
    pass


def valid_identity(value: str) -> bool:
    return bool(value) and len(value.encode("utf-8")) <= 128 and all(
        ord(char) >= 0x20 and ord(char) != 0x7F for char in value
    )


def build_catalog(
    package_dir: Path,
    map_set_id: str = MAP_SET_ID,
    era_map_id: str = ERA_MAP_ID,
    revision: int = 1,
    coordinate_reference_id: str = COORDINATE_REFERENCE_ID,
) -> bytes:
    if not all(valid_identity(v) for v in (map_set_id, era_map_id, coordinate_reference_id)):
        raise CatalogError("catalog identity strings must be non-empty printable UTF-8 within 128 bytes")
    if isinstance(revision, bool) or not isinstance(revision, int) or not 1 <= revision <= 0xFFFFFFFF:
        raise CatalogError("revision must be a positive uint32")

    manifest_path = package_dir / "map.stgmap2"
    try:
        manifest = manifest_path.read_bytes()
    except OSError as error:
        raise CatalogError(f"cannot read STGMAP02 manifest: {error}") from error
    if len(manifest) < 80 or len(manifest) > MAX_PROVINCE_PAYLOAD_BYTES:
        raise CatalogError("STGMAP02 manifest size is outside the Android Province payload bound")
    fields = struct.unpack_from("<8sHHIIIII", manifest)
    magic, version, header_bytes, flags, province_count, terrain_count, chunk_count, reserved = fields
    if magic != b"STGMAP02" or version not in (2, 3) or header_bytes != 80 or flags != 0 or reserved != 0:
        raise CatalogError("STGMAP02 manifest header is not supported")
    if province_count <= 0 or terrain_count <= 0 or chunk_count <= 0:
        raise CatalogError("STGMAP02 manifest counts must be positive")

    map_bytes = map_set_id.encode("utf-8")
    era_bytes = era_map_id.encode("utf-8")
    crs_bytes = coordinate_reference_id.encode("utf-8")
    path_bytes = b"map.stgmap2"
    strings = map_bytes + era_bytes + crs_bytes + path_bytes
    map_offset = 0
    era_offset = len(map_bytes)
    crs_offset = era_offset + len(era_bytes)
    path_offset = crs_offset + len(crs_bytes)

    records_offset = HEADER.size
    strings_offset = records_offset + RECORD.size
    total_size = strings_offset + len(strings)
    if total_size > MAX_CATALOG_BYTES:
        raise CatalogError("STGLYR01 catalog exceeds 64 KiB")

    digest = hashlib.sha256(manifest).digest()
    header = HEADER.pack(
        b"STGLYR01", 1, HEADER.size, 0, 1, province_count, revision,
        map_offset, len(map_bytes), 0, era_offset, len(era_bytes), 0,
        crs_offset, len(crs_bytes), 0, records_offset, strings_offset,
        len(strings), total_size,
    )
    record = RECORD.pack(
        1, 1, 1, 0, 2, 0, 0, path_offset, len(path_bytes), 0, digest, bytes(10)
    )
    result = header + record + strings
    if len(result) != total_size:
        raise CatalogError("internal STGLYR01 size mismatch")
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--package-dir", type=Path, required=True)
    parser.add_argument("--map-set-id", default=MAP_SET_ID)
    parser.add_argument("--era-map-id", default=ERA_MAP_ID)
    parser.add_argument("--revision", type=int, default=1)
    parser.add_argument("--coordinate-reference-id", default=COORDINATE_REFERENCE_ID)
    args = parser.parse_args()
    try:
        output = build_catalog(
            args.package_dir, args.map_set_id, args.era_map_id,
            args.revision, args.coordinate_reference_id,
        )
        (args.package_dir / "layers.stglayer").write_bytes(output)
    except (CatalogError, OSError) as error:
        parser.exit(2, f"STGLYR01 generator error: {error}\n")
    print(f"Generated {len(output)} STGLYR01 bytes for {args.era_map_id}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
