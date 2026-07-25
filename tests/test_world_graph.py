import copy
import json
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
CAMPAIGN = ROOT / "content" / "campaign.json"
VALIDATOR = ROOT / "tools" / "validate_world_graph.py"


class WorldGraphTests(unittest.TestCase):
    def run_validator(self, data):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "campaign.json"
            path.write_text(json.dumps(data), encoding="utf-8")
            return subprocess.run(
                ["python3", str(VALIDATOR), str(path)],
                cwd=ROOT,
                check=False,
                capture_output=True,
                text=True,
            )

    def test_authored_graph_passes(self):
        result = subprocess.run(
            ["python3", str(VALIDATOR), str(CAMPAIGN)],
            cwd=ROOT,
            check=False,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("finale=reachable", result.stdout)
        self.assertIn("vehicles=4", result.stdout)

    def test_missing_finale_fails(self):
        data = json.loads(CAMPAIGN.read_text(encoding="utf-8"))
        data["events"] = [
            event
            for event in data["events"]
            if event["id"] != "event.last-atlas-confrontation"
        ]
        result = self.run_validator(data)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("game ending", result.stderr)

    def test_ending_eligibility_divergence_fails(self):
        data = json.loads(CAMPAIGN.read_text(encoding="utf-8"))
        script = next(
            entry
            for entry in data["scripts"]
            if entry["id"] == "script.last-atlas-confrontation"
        )
        open_flag = next(
            instruction
            for instruction in script["skip"]
            if instruction["op"] == "flag"
            and instruction["args"][1] == "ending.open-margin"
        )
        open_flag["args"][1] = "ending.common-road"
        result = self.run_validator(data)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("postconditions diverge", result.stderr)

    def test_stranded_deep_water_vehicle_fails(self):
        data = json.loads(CAMPAIGN.read_text(encoding="utf-8"))
        data["vehicles"][1]["start"]["x"] = 10
        data["vehicles"][1]["worlds"] = ["world.overprint"]
        result = self.run_validator(data)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("deep-traversal", result.stderr)

    def test_transform_without_checkpoint_fails(self):
        data = json.loads(CAMPAIGN.read_text(encoding="utf-8"))
        script = next(
            entry
            for entry in data["scripts"]
            if entry["id"] == "script.manyroad-crossing"
        )
        for part in ("program", "skip"):
            script[part] = [
                instruction
                for instruction in script[part]
                if instruction["op"] != "checkpoint"
            ]
        result = self.run_validator(data)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("without recording a checkpoint", result.stderr)

    def test_one_way_route_must_reach_the_dungeon_workflow(self):
        data = json.loads(CAMPAIGN.read_text(encoding="utf-8"))
        interaction = next(
            entry
            for entry in data["map_interactions"]
            if entry["kind"] == "one-way"
        )
        interaction["next_x"] = 2
        interaction["next_y"] = 5
        result = self.run_validator(data)
        self.assertNotEqual(result.returncode, 0)
        self.assertTrue(
            "unreachable authored interactions" in result.stderr
            or "unreachable authored events" in result.stderr,
            result.stderr,
        )


if __name__ == "__main__":
    unittest.main()
