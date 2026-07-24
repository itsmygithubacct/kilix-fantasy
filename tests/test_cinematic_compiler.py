#!/usr/bin/env python3
"""Negative, integrity, and determinism tests for cinematic compilation."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "compile_cinematics", ROOT / "tools" / "compile_cinematics.py"
)
assert SPEC is not None and SPEC.loader is not None
COMPILER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(COMPILER)


class CinematicCompilerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.index_path = ROOT / "assets/graphics/cinematics/index.json"
        cls.locale_path = ROOT / "content/locales/en-US/cinematics.json"
        cls.derivatives_path = (
            ROOT / "assets/graphics/cinematics/derivatives.json"
        )
        cls.index = json.loads(cls.index_path.read_text(encoding="utf-8"))
        cls.locale = json.loads(cls.locale_path.read_text(encoding="utf-8"))
        cls.derivatives = json.loads(
            cls.derivatives_path.read_text(encoding="utf-8")
        )

    def write(self, value: dict) -> Path:
        temporary = tempfile.NamedTemporaryFile(
            mode="w", suffix=".json", encoding="utf-8", delete=False
        )
        with temporary:
            json.dump(value, temporary)
        self.addCleanup(Path(temporary.name).unlink, missing_ok=True)
        return Path(temporary.name)

    def load(
        self,
        *,
        index: dict | None = None,
        locale: dict | None = None,
        derivatives: dict | None = None,
    ) -> dict:
        return COMPILER.load_cinematics(
            self.write(index if index is not None else self.index),
            self.write(locale if locale is not None else self.locale),
            self.write(
                derivatives if derivatives is not None else self.derivatives
            ),
            root=ROOT,
            verify_input_links=False,
        )

    def test_checked_in_cinematics_are_valid_and_deterministic(self) -> None:
        data = COMPILER.load_cinematics(
            self.index_path,
            self.locale_path,
            self.derivatives_path,
            root=ROOT,
        )
        self.assertEqual(len(data["scenes"]), 11)
        self.assertEqual(
            COMPILER.render_header(data), COMPILER.render_header(data)
        )
        campaign = json.loads(
            (ROOT / "content/campaign.json").read_text(encoding="utf-8")
        )
        hooks = {
            encounter["on_complete_cinematic"]
            for encounter in campaign["encounters"]
            if "on_complete_cinematic" in encounter
        }
        self.assertTrue(hooks)
        self.assertLessEqual(
            hooks, {scene["id"] for scene in data["scenes"]}
        )

    def test_generated_header_is_replaced_atomically(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            destination = Path(directory) / "generated.h"
            destination.write_text("old", encoding="utf-8")
            COMPILER.write_atomic(destination, "new\n")
            self.assertEqual(destination.read_text(encoding="utf-8"), "new\n")
            self.assertEqual(list(destination.parent.glob(".*.tmp")), [])

    def test_missing_localized_text_is_rejected(self) -> None:
        locale = deepcopy(self.locale)
        del locale["strings"]["cin.crown-unbound.line-1"]
        with self.assertRaisesRegex(SystemExit, "no bounded printable localization"):
            self.load(locale=locale)

    def test_duplicate_semantic_trigger_is_rejected(self) -> None:
        index = deepcopy(self.index)
        index["scenes"][1]["trigger_id"] = index["scenes"][0]["trigger_id"]
        with self.assertRaisesRegex(SystemExit, "must be unique"):
            self.load(index=index)

    def test_derivative_checksum_mismatch_is_rejected(self) -> None:
        derivatives = deepcopy(self.derivatives)
        derivatives["scenes"][0]["runtime"]["sha256_png"] = "0" * 64
        with self.assertRaisesRegex(SystemExit, "integrity check failed"):
            self.load(derivatives=derivatives)

    def test_script_page_limit_is_enforced(self) -> None:
        index = deepcopy(self.index)
        index["scenes"][0]["script"] *= 2
        with self.assertRaisesRegex(SystemExit, "script must contain"):
            self.load(index=index)


if __name__ == "__main__":
    unittest.main()
