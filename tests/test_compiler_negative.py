#!/usr/bin/env python3
"""Coverage and determinism tests for the malformed-content corpus."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import sys
import unittest


ROOT = Path(__file__).resolve().parents[1]
CORPUS = ROOT / "tests" / "fixtures" / "compiler-negative.json"
SPEC = importlib.util.spec_from_file_location(
    "validate_compiler_negative",
    ROOT / "tools" / "validate_compiler_negative.py",
)
assert SPEC is not None and SPEC.loader is not None
VALIDATOR = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = VALIDATOR
SPEC.loader.exec_module(VALIDATOR)
EXPECTED_CRC = 0x72F8214E


class CompilerNegativeCorpusTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.manifest = json.loads(CORPUS.read_text(encoding="utf-8"))

    def test_every_record_and_relation_rejects_deterministically(self) -> None:
        first = VALIDATOR.validate_corpus(CORPUS)
        second = VALIDATOR.validate_corpus(CORPUS)
        self.assertEqual(first, second)
        self.assertEqual(first.cases, 132)
        self.assertEqual(first.records, 34)
        self.assertEqual(first.relations, 82)
        self.assertEqual(first.spell_fields, 16)
        self.assertEqual(first.campaign_cases, 124)
        self.assertEqual(first.cinematic_cases, 8)
        self.assertEqual(first.crc32, EXPECTED_CRC)

    def test_coverage_inventory_cannot_be_reduced(self) -> None:
        manifest = deepcopy(self.manifest)
        manifest["cases"].pop()
        with self.assertRaisesRegex(SystemExit, "coverage is incomplete"):
            VALIDATOR.validate_manifest(manifest)

    def test_case_coverage_cannot_be_duplicated(self) -> None:
        manifest = deepcopy(self.manifest)
        manifest["cases"][1]["coverage"] = \
            manifest["cases"][0]["coverage"]
        with self.assertRaisesRegex(SystemExit, "case 1 contract is invalid"):
            VALIDATOR.validate_manifest(manifest)


if __name__ == "__main__":
    unittest.main()
