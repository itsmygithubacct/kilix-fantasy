#!/usr/bin/env python3
"""Runtime-localization compiler and deterministic audit tests."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
SPEC = importlib.util.spec_from_file_location(
    "compile_localization", ROOT / "tools" / "compile_localization.py"
)
assert SPEC is not None and SPEC.loader is not None
COMPILER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(COMPILER)


class LocalizationCompilerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.campaign_path = ROOT / "content/campaign.json"
        cls.rules_path = ROOT / "content/rules.json"
        cls.locale_path = ROOT / "content/locales/en-US/game.json"
        cls.campaign = json.loads(
            cls.campaign_path.read_text(encoding="utf-8")
        )
        cls.locale = json.loads(
            cls.locale_path.read_text(encoding="utf-8")
        )

    def write(self, value: dict) -> Path:
        temporary = tempfile.NamedTemporaryFile(
            mode="w", suffix=".json", encoding="utf-8", delete=False
        )
        with temporary:
            json.dump(value, temporary)
        path = Path(temporary.name)
        self.addCleanup(path.unlink, missing_ok=True)
        return path

    def load(
        self, campaign: dict | None = None, locale: dict | None = None
    ) -> dict:
        return COMPILER.load_localization(
            self.write(campaign) if campaign is not None
            else self.campaign_path,
            self.rules_path,
            self.write(locale) if locale is not None
            else self.locale_path,
        )

    def test_checked_in_catalog_is_complete_and_deterministic(self) -> None:
        data = self.load()
        self.assertEqual(len(data["records"]), 2050)
        self.assertEqual(
            data["domain_counts"],
            {
                "dialogue": 1233,
                "battle": 291,
                "equipment": 336,
                "ability": 190,
            },
        )
        self.assertEqual(
            COMPILER.render_header(data), COMPILER.render_header(data)
        )

    def test_missing_and_unknown_string_ids_are_rejected(self) -> None:
        locale = deepcopy(self.locale)
        del locale["strings"]["ability.spell.fire.name"]
        with self.assertRaisesRegex(
            SystemExit, "runtime locale string set differs"
        ):
            self.load(locale=locale)
        locale = deepcopy(self.locale)
        locale["strings"]["ability.spell.unknown.name"] = "Unknown"
        with self.assertRaisesRegex(
            SystemExit, "runtime locale string set differs"
        ):
            self.load(locale=locale)

    def test_source_drift_and_unsupported_glyphs_are_rejected(self) -> None:
        locale = deepcopy(self.locale)
        locale["strings"]["ability.spell.fire.name"] = "Flame"
        with self.assertRaisesRegex(
            SystemExit, "en-US localization differs from source"
        ):
            self.load(locale=locale)
        campaign = deepcopy(self.campaign)
        locale = deepcopy(self.locale)
        campaign["spells"][1]["name"] = "Fíre"
        locale["strings"]["ability.spell.fire.name"] = "Fíre"
        with self.assertRaisesRegex(
            SystemExit, "localizable source is invalid"
        ):
            self.load(campaign=campaign, locale=locale)

    def test_pseudolocale_overflow_is_rejected(self) -> None:
        campaign = deepcopy(self.campaign)
        locale = deepcopy(self.locale)
        oversized = "A" * 190
        campaign["field_guide"]["tutorials"][0]["text"] = oversized
        locale[
            "strings"
        ]["dialogue.tutorial.exploration.text"] = oversized
        with self.assertRaisesRegex(
            SystemExit, "pseudolocalized string exceeds layout"
        ):
            self.load(campaign=campaign, locale=locale)

    def test_variables_and_plural_forms_are_strict(self) -> None:
        locale = deepcopy(self.locale)
        locale["templates"][1]["one"] = (
            "{source} hits for {count} point."
        )
        with self.assertRaisesRegex(
            SystemExit, "template placeholders differ"
        ):
            self.load(locale=locale)
        locale = deepcopy(self.locale)
        locale["templates"][1]["other"] = locale["templates"][1]["one"]
        locale["templates"][2]["other"] = locale["templates"][2]["one"]
        with self.assertRaisesRegex(
            SystemExit, "must exercise plural selection"
        ):
            self.load(locale=locale)
        locale = deepcopy(self.locale)
        locale["templates"][1]["domain"] = "ability"
        with self.assertRaisesRegex(
            SystemExit, "template record is invalid"
        ):
            self.load(locale=locale)
        locale = deepcopy(self.locale)
        locale["templates"][1]["variables"] = {
            "attacker": "Bellweather Clapper",
            "target": "Mira Stormwritten",
        }
        locale["templates"][1]["one"] = (
            "{attacker} hits {target} for {count} point."
        )
        locale["templates"][1]["other"] = (
            "{attacker} hits {target} for {count} points."
        )
        with self.assertRaisesRegex(
            SystemExit, "template record is invalid"
        ):
            self.load(locale=locale)

    def test_campaign_overlay_uses_validated_locale_values(self) -> None:
        data = self.load()
        campaign = deepcopy(self.campaign)
        rules = json.loads(self.rules_path.read_text(encoding="utf-8"))
        COMPILER.apply_localized_strings(
            campaign, rules, data["records"]
        )
        self.assertEqual(campaign["spells"][1]["name"], "Fire")
        self.assertEqual(
            campaign["events"][0]["lines"][0],
            self.locale["strings"]["dialogue.event.ione-call.line-1"],
        )


class LocalizationRuntimeTests(unittest.TestCase):
    def test_runtime_audit_passes(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--localization-test"],
            cwd=ROOT,
            check=True,
            capture_output=True,
            text=True,
        )
        self.assertIn("pseudo=complete", result.stdout)
        self.assertIn("overflow=reject", result.stdout)

    def test_runtime_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--localization-test", "extra"],
            cwd=ROOT,
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--localization-test", result.stderr)

    def test_longest_pseudolocale_render_passes(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "localization.ppm"
            result = subprocess.run(
                [
                    str(BINARY),
                    "--localization-render-test",
                    str(path),
                ],
                cwd=ROOT,
                check=True,
                capture_output=True,
                text=True,
            )
            self.assertTrue(path.is_file())
            self.assertIn("pseudo=longest-complete", result.stdout)


if __name__ == "__main__":
    unittest.main()
