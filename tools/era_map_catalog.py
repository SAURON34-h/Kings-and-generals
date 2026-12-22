#!/usr/bin/env python3
"""Validate a versioned catalog of immutable Strategos Maximum era-map packages."""
from __future__ import annotations
import argparse
import json
import re
from pathlib import Path, PurePosixPath
from typing import Any

_HASH = re.compile(r"^[0-9a-f]{64}$")


class CatalogError(ValueError):
    pass


def _safe_relative_path(value: Any, field: str) -> str:
    if not isinstance(value, str) or not value or "\\" in value or "\x00" in value:
        raise CatalogError(f"{field} must be a safe package-relative path")
    path = PurePosixPath(value)
    if path.is_absolute() or any(part in ("", ".", "..") for part in value.split("/")):
        raise CatalogError(f"{field} must not contain absolute or traversal segments")
    return value


def validate_catalog(doc: Any) -> dict:
    if not isinstance(doc, dict):
        raise CatalogError("catalog must be an object")
    if doc.get("format") != "STGCAT01" or doc.get("version") != 1:
        raise CatalogError("unsupported catalog format/version")
    maps = doc.get("era_maps")
    if not isinstance(maps, list) or not maps:
        raise CatalogError("era_maps must be a non-empty array")
    identities = set()
    for i, entry in enumerate(maps):
        if not isinstance(entry, dict):
            raise CatalogError(f"era_maps[{i}] must be an object")
        map_id, revision = entry.get("map_id"), entry.get("revision")
        if not isinstance(map_id, str) or not map_id.strip() or len(map_id) > 128:
            raise CatalogError(f"era_maps[{i}].map_id is invalid")
        if isinstance(revision, bool) or not isinstance(revision, int) or revision < 1:
            raise CatalogError(f"era_maps[{i}].revision must be a positive integer")
        key = (map_id, revision)
        if key in identities:
            raise CatalogError(f"duplicate era-map identity {map_id}@{revision}")
        identities.add(key)
        count = entry.get("province_count")
        if isinstance(count, bool) or not isinstance(count, int) or count < 1 or count > 4_000_000:
            raise CatalogError(f"era_maps[{i}].province_count is out of range")
        coord = entry.get("coordinate_system")
        if not isinstance(coord, str) or not coord.strip() or len(coord) > 128:
            raise CatalogError(f"era_maps[{i}].coordinate_system is invalid")
        _safe_relative_path(entry.get("package_path"), f"era_maps[{i}].package_path")
        digest = entry.get("content_sha256")
        if not isinstance(digest, str) or not _HASH.fullmatch(digest):
            raise CatalogError(f"era_maps[{i}].content_sha256 must be a lowercase SHA-256 hex digest")

    transitions = doc.get("lineage", [])
    if not isinstance(transitions, list):
        raise CatalogError("lineage must be an array")
    seen = set()
    for i, entry in enumerate(transitions):
        if not isinstance(entry, dict):
            raise CatalogError(f"lineage[{i}] must be an object")
        source = (entry.get("source_map_id"), entry.get("source_revision"))
        target = (entry.get("target_map_id"), entry.get("target_revision"))
        if source not in identities or target not in identities:
            raise CatalogError(f"lineage[{i}] references an era-map revision absent from catalog")
        if source == target:
            raise CatalogError(f"lineage[{i}] source and target must differ")
        path = _safe_relative_path(entry.get("path"), f"lineage[{i}].path")
        key = (source, target)
        if key in seen:
            raise CatalogError(f"duplicate lineage transition {source} -> {target}")
        seen.add(key)

    return {"era_map_count": len(maps), "lineage_count": len(transitions)}


def load_and_validate(path: Path) -> dict:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise CatalogError(f"cannot read catalog: {exc}") from exc
    return validate_catalog(data)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("catalog", type=Path)
    args = parser.parse_args()
    try:
        summary = load_and_validate(args.catalog)
    except CatalogError as exc:
        parser.error(str(exc))
    print(json.dumps(summary, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
