import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from era_map_lineage import LineageError, validate_document


def base(transitions):
    return {
        "format": "STGLINE01", "version": 1,
        "source_map": {"map_id": "medieval", "revision": 1, "province_count": 5},
        "target_map": {"map_id": "modern", "revision": 2, "province_count": 7},
        "transitions": transitions,
    }


class EraMapLineageTests(unittest.TestCase):
    def test_valid_split_and_merge(self):
        doc = base([
            {"relation": "split", "source_ids": [0], "target_ids": [0, 1],
             "allocations": [
                 {"source_id": 0, "target_id": 0, "weight": 0.6},
                 {"source_id": 0, "target_id": 1, "weight": 0.4}]},
            {"relation": "merged", "source_ids": [1, 2], "target_ids": [2]},
            {"relation": "unchanged", "source_ids": [3], "target_ids": [3]},
            {"relation": "created", "source_ids": [], "target_ids": [4]},
            {"relation": "removed", "source_ids": [4], "target_ids": []},
        ])
        result = validate_document(doc)
        self.assertEqual(result["transition_count"], 5)
        self.assertEqual(result["source_map"], "medieval")

    def test_rejects_same_map_revision(self):
        doc = base([])
        doc["target_map"] = dict(doc["source_map"])
        with self.assertRaisesRegex(LineageError, "different map revisions"):
            validate_document(doc)

    def test_rejects_out_of_range_ids(self):
        doc = base([{"relation": "unchanged", "source_ids": [9], "target_ids": [0]}])
        with self.assertRaisesRegex(LineageError, "out-of-range"):
            validate_document(doc)

    def test_rejects_invalid_split_cardinality(self):
        doc = base([{"relation": "split", "source_ids": [0], "target_ids": [0]}])
        with self.assertRaisesRegex(LineageError, "at least two"):
            validate_document(doc)

    def test_rejects_allocation_sum_not_one(self):
        doc = base([{"relation": "split", "source_ids": [0], "target_ids": [0, 1],
                     "allocations": [{"source_id": 0, "target_id": 0, "weight": 0.7},
                                     {"source_id": 0, "target_id": 1, "weight": 0.2}]}])
        with self.assertRaisesRegex(LineageError, "must sum to 1"):
            validate_document(doc)

    def test_rejects_duplicate_allocation_pair(self):
        doc = base([{"relation": "split", "source_ids": [0], "target_ids": [0, 1],
                     "allocations": [{"source_id": 0, "target_id": 0, "weight": 0.5},
                                     {"source_id": 0, "target_id": 0, "weight": 0.5}]}])
        with self.assertRaisesRegex(LineageError, "repeats an allocation pair"):
            validate_document(doc)

    def test_rejects_duplicate_province_ids(self):
        doc = base([{"relation": "merged", "source_ids": [1, 1], "target_ids": [2]}])
        with self.assertRaisesRegex(LineageError, "duplicate province IDs"):
            validate_document(doc)

    def test_rejects_unknown_relation(self):
        doc = base([{"relation": "teleport", "source_ids": [0], "target_ids": [0]}])
        with self.assertRaisesRegex(LineageError, "unknown"):
            validate_document(doc)


if __name__ == "__main__":
    unittest.main()
