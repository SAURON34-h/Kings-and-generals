import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from era_map_catalog import CatalogError, validate_catalog


def entry(map_id, revision, count=7000, path=None):
    return {"map_id": map_id, "revision": revision, "province_count": count,
            "coordinate_system": "strategos-world-v1",
            "package_path": path or f"maps/{map_id}/r{revision}",
            "content_sha256": "a" * 64}


def catalog():
    return {"format": "STGCAT01", "version": 1,
            "era_maps": [entry("antiquity", 1), entry("medieval", 1, 8200)],
            "lineage": [{"source_map_id": "antiquity", "source_revision": 1,
                         "target_map_id": "medieval", "target_revision": 1,
                         "path": "lineage/antiquity-to-medieval.json"}]}


class EraMapCatalogTests(unittest.TestCase):
    def test_valid_catalog(self):
        result = validate_catalog(catalog())
        self.assertEqual(result, {"era_map_count": 2, "lineage_count": 1})

    def test_rejects_duplicate_identity(self):
        doc = catalog()
        doc["era_maps"].append(entry("antiquity", 1))
        with self.assertRaisesRegex(CatalogError, "duplicate"):
            validate_catalog(doc)

    def test_rejects_bad_hash(self):
        doc = catalog()
        doc["era_maps"][0]["content_sha256"] = "xyz"
        with self.assertRaisesRegex(CatalogError, "SHA-256"):
            validate_catalog(doc)

    def test_rejects_path_traversal(self):
        doc = catalog()
        doc["era_maps"][0]["package_path"] = "maps/../private"
        with self.assertRaisesRegex(CatalogError, "traversal"):
            validate_catalog(doc)

    def test_rejects_absolute_path(self):
        doc = catalog()
        doc["lineage"][0]["path"] = "/tmp/lineage.json"
        with self.assertRaisesRegex(CatalogError, "absolute"):
            validate_catalog(doc)

    def test_rejects_missing_lineage_map(self):
        doc = catalog()
        doc["lineage"][0]["target_map_id"] = "future"
        with self.assertRaisesRegex(CatalogError, "absent from catalog"):
            validate_catalog(doc)

    def test_rejects_same_source_and_target(self):
        doc = catalog()
        doc["lineage"][0]["target_map_id"] = "antiquity"
        with self.assertRaisesRegex(CatalogError, "must differ"):
            validate_catalog(doc)

    def test_rejects_invalid_province_count(self):
        doc = catalog()
        doc["era_maps"][0]["province_count"] = 0
        with self.assertRaisesRegex(CatalogError, "out of range"):
            validate_catalog(doc)


if __name__ == "__main__":
    unittest.main()
