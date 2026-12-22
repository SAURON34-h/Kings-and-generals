#!/usr/bin/env python3
"""Validate STGLINE01 province-lineage documents between immutable era maps."""
from __future__ import annotations
import argparse
import json
import math
from pathlib import Path
from typing import Any

RELATIONS = {"unchanged", "renamed", "split", "merged", "partition_changed", "created", "removed"}


class LineageError(ValueError):
    pass


def _object(value: Any, name: str) -> dict:
    if not isinstance(value, dict):
        raise LineageError(f"{name} must be an object")
    return value


def _map_ref(value: Any, name: str) -> tuple[str, int, int]:
    obj = _object(value, name)
    map_id = obj.get("map_id")
    revision = obj.get("revision")
    province_count = obj.get("province_count")
    if not isinstance(map_id, str) or not map_id.strip() or len(map_id) > 128:
        raise LineageError(f"{name}.map_id must be a non-empty string of at most 128 characters")
    for key, val in (("revision", revision), ("province_count", province_count)):
        if isinstance(val, bool) or not isinstance(val, int) or val < (1 if key == "revision" else 0):
            raise LineageError(f"{name}.{key} must be a valid non-negative integer")
    return map_id, revision, province_count


def validate_document(doc: Any) -> dict:
    root = _object(doc, "document")
    if root.get("format") != "STGLINE01" or root.get("version") != 1:
        raise LineageError("unsupported lineage format/version")
    source = _map_ref(root.get("source_map"), "source_map")
    target = _map_ref(root.get("target_map"), "target_map")
    if source[:2] == target[:2]:
        raise LineageError("source and target must be different map revisions")
    records = root.get("transitions")
    if not isinstance(records, list):
        raise LineageError("transitions must be an array")

    seen_keys = set()
    for index, raw in enumerate(records):
        rec = _object(raw, f"transitions[{index}]")
        relation = rec.get("relation")
        if not isinstance(relation, str) or relation not in RELATIONS:
            raise LineageError(f"transitions[{index}].relation is unknown")
        src = rec.get("source_ids", [])
        dst = rec.get("target_ids", [])
        if not isinstance(src, list) or not isinstance(dst, list):
            raise LineageError(f"transitions[{index}] source_ids and target_ids must be arrays")
        for label, ids, limit in (("source", src, source[2]), ("target", dst, target[2])):
            for pid in ids:
                if isinstance(pid, bool) or not isinstance(pid, int) or not 0 <= pid < limit:
                    raise LineageError(f"transitions[{index}] has out-of-range {label} province ID")
            if len(set(ids)) != len(ids):
                raise LineageError(f"transitions[{index}] contains duplicate province IDs")
        cardinality = {
            "unchanged": (1, 1), "renamed": (1, 1), "split": (1, None),
            "merged": (None, 1), "partition_changed": (None, None),
            "created": (0, 1), "removed": (1, 0),
        }[relation]
        if (cardinality[0] is not None and len(src) != cardinality[0]) or (cardinality[1] is not None and len(dst) != cardinality[1]):
            raise LineageError(f"transitions[{index}] has invalid cardinality for {relation}")
        if relation == "split" and len(dst) < 2:
            raise LineageError(f"transitions[{index}] split requires at least two targets")
        if relation == "merged" and len(src) < 2:
            raise LineageError(f"transitions[{index}] merged requires at least two sources")
        if relation == "partition_changed" and (not src or not dst):
            raise LineageError(f"transitions[{index}] partition_changed requires sources and targets")

        key = (relation, tuple(src), tuple(dst))
        if key in seen_keys:
            raise LineageError(f"transitions[{index}] duplicates an earlier transition")
        seen_keys.add(key)

        allocations = rec.get("allocations")
        if allocations is not None:
            if not isinstance(allocations, list) or not src or not dst:
                raise LineageError(f"transitions[{index}] allocations require source and target IDs")
            local_pairs = set()
            local_sums = {pid: 0.0 for pid in src}
            for j, allocation in enumerate(allocations):
                allocation = _object(allocation, f"transitions[{index}].allocations[{j}]")
                sid, tid, weight = allocation.get("source_id"), allocation.get("target_id"), allocation.get("weight")
                if sid not in src or tid not in dst:
                    raise LineageError(f"transitions[{index}] allocation references an unrelated province")
                if isinstance(weight, bool) or not isinstance(weight, (int, float)) or not math.isfinite(weight) or not 0 < weight <= 1:
                    raise LineageError(f"transitions[{index}] allocation weight must be finite and in (0, 1]")
                pair = (sid, tid)
                if pair in local_pairs:
                    raise LineageError(f"transitions[{index}] repeats an allocation pair")
                local_pairs.add(pair)
                local_sums[sid] += weight
            for sid, total in local_sums.items():
                if abs(total - 1.0) > 1e-6:
                    raise LineageError(f"transitions[{index}] allocation weights for source {sid} must sum to 1")

    return {
        "source_map": source[0], "source_revision": source[1],
        "target_map": target[0], "target_revision": target[1],
        "transition_count": len(records),
    }


def load_and_validate(path: Path) -> dict:
    try:
        doc = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise LineageError(f"cannot read lineage document: {exc}") from exc
    return validate_document(doc)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("lineage", type=Path)
    args = parser.parse_args()
    try:
        summary = load_and_validate(args.lineage)
    except LineageError as exc:
        parser.error(str(exc))
    print(json.dumps(summary, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
