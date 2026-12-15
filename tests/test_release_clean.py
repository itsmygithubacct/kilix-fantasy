#!/usr/bin/env python3
"""Source, media, provenance, path, and license release-policy coverage."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import sys
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "validate_release_clean",
    ROOT / "tools" / "validate_release_clean.py",
)
assert SPEC is not None and SPEC.loader is not None
VALIDATOR = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = VALIDATOR
SPEC.loader.exec_module(VALIDATOR)
# Painted backdrops and cast sheets retain their original masters, prompts
# and runtime derivatives. The CRC covers media provenance and SDK pins.
EXPECTED_SOURCE_CRC = 0x5c4663a1


class ReleaseCleanTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.policy = json.loads(
            (ROOT / "content" / "release-clean.json").read_text(
                encoding="utf-8"
            )
        )
        cls.source_reader = staticmethod(VALIDATOR._source_reader(ROOT))

    def reader_with(
        self, path: str, document: dict
    ):
        encoded = (
            json.dumps(document, sort_keys=True) + "\n"
        ).encode("utf-8")

        def read(candidate: str) -> bytes:
            if candidate == path:
                return encoded
            return self.source_reader(candidate)

        return read

    def test_checked_in_source_inventory_is_clean_and_deterministic(
        self,
    ) -> None:
        first = VALIDATOR.validate_source(ROOT, self.policy)
        second = VALIDATOR.validate_source(ROOT, self.policy)
        self.assertEqual(first, second)
        # Adding source modules or documentation must not require updating an
        # unrelated snapshot. Exact media coverage and provenance remain below.
        self.assertGreater(first.files, first.media)
        self.assertEqual(first.media, 995)
        self.assertEqual(first.submodules, 2)
        self.assertEqual(first.licenses, 16)
        self.assertEqual(first.crc32, EXPECTED_SOURCE_CRC)

    def test_policy_cannot_be_weakened(self) -> None:
        cases = []
        policy = deepcopy(self.policy)
        policy["content_origin"]["campaign"] = "unknown"
        cases.append((policy, "content-origin policy"))
        policy = deepcopy(self.policy)
        policy["source"]["forbidden_extensions"].remove(".rom")
        cases.append((policy, "forbidden extensions"))
        policy = deepcopy(self.policy)
        policy["source"]["forbidden_path_components"].remove("research")
        cases.append((policy, "forbidden path components"))
        policy = deepcopy(self.policy)
        policy["source"]["blocked_signatures"][0]["hex"] = "00000000"
        cases.append((policy, "blocked signatures"))
        policy = deepcopy(self.policy)
        policy["source"]["submodules"][0]["url"] = "https://invalid.test/x"
        cases.append((policy, "submodule inventory"))
        policy = deepcopy(self.policy)
        policy["package"]["forbidden_executable_options"].pop()
        cases.append((policy, "executable option policy"))
        policy = deepcopy(self.policy)
        policy["package"]["license_mappings"].pop()
        cases.append((policy, "license mappings"))
        for mutated, message in cases:
            with self.subTest(message=message):
                with self.assertRaisesRegex(
                    VALIDATOR.ReleaseCleanError, message
                ):
                    VALIDATOR.validate_policy(mutated)

    def test_enemy_import_sheet_is_pinned_and_source_only(self) -> None:
        catalog = VALIDATOR.collect_media_catalog(
            self.policy, self.source_reader, verify_source_media=True
        )
        sheets = [p for p in catalog.source if p.startswith("tools/derivations/")]
        self.assertEqual(len(sheets), 1)
        sheet = sheets[0]
        self.assertEqual(Path(sheet).stem, catalog.source[sheet])
        self.assertNotIn(sheet, catalog.package)

        def altered(path: str) -> bytes:
            return b"wrong sheet" if path == sheet else self.source_reader(path)

        with self.assertRaisesRegex(VALIDATOR.ReleaseCleanError, "media hash mismatch"):
            VALIDATOR.collect_media_catalog(
                self.policy, altered, verify_source_media=True
            )

    def test_generated_art_prompts_are_pinned(self) -> None:
        prompt = "assets/graphics/source/painted/spells-prompt.txt"

        def changed_prompt(path: str) -> bytes:
            return b"different brief" if path == prompt else self.source_reader(path)

        with self.assertRaisesRegex(VALIDATOR.ReleaseCleanError, "prompt checksum differs"):
            VALIDATOR.collect_media_catalog(self.policy, changed_prompt, verify_source_media=True)

    def test_media_provenance_and_hashes_are_enforced(self) -> None:
        audio_provenance_path = self.policy["source"][
            "declared_media"
        ]["audio_provenance"]
        audio_provenance = json.loads(
            self.source_reader(audio_provenance_path)
        )
        audio_provenance["collections"][0]["license"] = "unknown"
        with self.assertRaisesRegex(
            VALIDATOR.ReleaseCleanError, "unapproved license"
        ):
            VALIDATOR.collect_media_catalog(
                self.policy,
                self.reader_with(
                    audio_provenance_path, audio_provenance
                ),
                verify_source_media=True,
            )

        audio_manifest_path = self.policy["source"][
            "declared_media"
        ]["audio_manifest"]
        audio_manifest = json.loads(self.source_reader(audio_manifest_path))
        audio_manifest["artifacts"][0]["sources"] = [
            "unknown_generator/sources/unknown.wav"
        ]
        with self.assertRaisesRegex(
            VALIDATOR.ReleaseCleanError, "undeclared sources"
        ):
            VALIDATOR.collect_media_catalog(
                self.policy,
                self.reader_with(audio_manifest_path, audio_manifest),
                verify_source_media=True,
            )

        graphics_sources_path = self.policy["source"][
            "declared_media"
        ]["graphics_sources"]
        graphics_sources = json.loads(
            self.source_reader(graphics_sources_path)
        )
        graphics_sources["provenance"][
            "original_project_material_only"
        ] = False
        with self.assertRaisesRegex(
            VALIDATOR.ReleaseCleanError, "source provenance"
        ):
            VALIDATOR.collect_media_catalog(
                self.policy,
                self.reader_with(
                    graphics_sources_path, graphics_sources
                ),
                verify_source_media=True,
            )

        graphics_sources = json.loads(
            self.source_reader(graphics_sources_path)
        )
        graphics_sources["assets"][0]["sha256"] = "0" * 64
        with self.assertRaisesRegex(
            VALIDATOR.ReleaseCleanError, "media hash mismatch"
        ):
            VALIDATOR.collect_media_catalog(
                self.policy,
                self.reader_with(
                    graphics_sources_path, graphics_sources
                ),
                verify_source_media=True,
            )

    def test_paths_signatures_and_private_roots_are_rejected(self) -> None:
        for path, message in (
            ("assets/unknown.sfc", "forbidden release extension"),
            (
                "assets/research/notes.txt",
                "forbidden release path component",
            ),
            ("../escape.txt", "unsafe release path"),
        ):
            with self.subTest(path=path):
                with self.assertRaisesRegex(
                    VALIDATOR.ReleaseCleanError, message
                ):
                    VALIDATOR._path_policy(path, self.policy)

        signature = bytes.fromhex(
            self.policy["source"]["blocked_signatures"][0]["hex"]
        )
        self.assertEqual(
            VALIDATOR._blocked_signature(signature, self.policy),
            "cartridge-container",
        )
        private_path = (
            "/" + self.policy["source"]["private_path_roots"][0]
            + "/player/source"
        )
        self.assertTrue(
            VALIDATOR._private_path_in_text(
                f"input={private_path}", self.policy
            )
        )


if __name__ == "__main__":
    unittest.main()
