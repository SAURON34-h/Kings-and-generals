import hashlib
import struct
import tempfile
import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from generate_stglayer_catalog import (
    HEADER, RECORD, CatalogError, build_catalog,
)


class STGLYR01GeneratorTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.package = Path(self.temp.name)
        self.manifest = (
            struct.pack("<8sHHIIIII", b"STGMAP02", 2, 80, 0, 200, 4, 12, 0)
            + bytes(80 - struct.calcsize("<8sHHIIIII"))
        )
        (self.package / "map.stgmap2").write_bytes(self.manifest)

    def test_deterministic_province_catalog_binds_manifest_digest(self):
        first = build_catalog(self.package)
        second = build_catalog(self.package)
        self.assertEqual(first, second)
        self.assertEqual(len(first), HEADER.size + RECORD.size + len(
            b"synthetic-fixturesorganic-200-v1local-planar-v1map.stgmap2"
        ))
        fields = HEADER.unpack_from(first)
        self.assertEqual(fields[:8], (
            b"STGLYR01", 1, 68, 0, 1, 200, 1, 0
        ))
        record = RECORD.unpack_from(first, HEADER.size)
        self.assertEqual(record[:10], (1, 1, 1, 0, 2, 0, 0, 47, 11, 0))
        self.assertEqual(record[10], hashlib.sha256(self.manifest).digest())
        self.assertEqual(first[HEADER.size + RECORD.size:], (
            b"synthetic-fixturesorganic-200-v1local-planar-v1map.stgmap2"
        ))

    def test_accepts_stgmap02_manifest_v3(self):
        version3 = bytearray(self.manifest)
        version3[8:10] = struct.pack("<H", 3)
        (self.package / "map.stgmap2").write_bytes(version3)
        catalog = build_catalog(self.package)
        record = RECORD.unpack_from(catalog, HEADER.size)
        self.assertEqual(record[10], hashlib.sha256(version3).digest())

    def test_rejects_unsupported_or_malformed_manifest(self):
        (self.package / "map.stgmap2").write_bytes(b"not a manifest")
        with self.assertRaises(CatalogError):
            build_catalog(self.package)
        (self.package / "map.stgmap2").write_bytes(
            struct.pack("<8sHHIIIII", b"STGMAP02", 1, 80, 0, 200, 4, 12, 0) + bytes(48)
        )
        with self.assertRaises(CatalogError):
            build_catalog(self.package)

    def test_rejects_unsafe_identity_and_revision(self):
        with self.assertRaises(CatalogError):
            build_catalog(self.package, map_set_id="x" * 129)
        with self.assertRaises(CatalogError):
            build_catalog(self.package, revision=0)
        with self.assertRaises(CatalogError):
            build_catalog(self.package, coordinate_reference_id="bad\ncrs")


if __name__ == "__main__":
    unittest.main()
