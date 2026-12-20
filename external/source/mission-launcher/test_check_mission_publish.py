import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from check_mission_publish import Index, check_resources, verify
from test_build_mission_package import addon


class PublishTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.repo = Path(folder.name) / "MissionsDev"
        self.world = "worlds/Example.ent"
        self.header = "Missions/New.conf"
        self.legacy = "Configs/Missions/Old.conf"
        resources = {self.header: "1" * 16, self.world: "2" * 16, self.legacy: "3" * 16}
        addon(self.repo, "62D55563549DA97C", resources)
        self.index = Index(self.repo / "resourceDatabase.rdb")
        self.tracked = set()
        for path, key in resources.items():
            file = self.repo / path
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_text('GC_MissionHeader { World "{2222222222222222}worlds/Example.ent" }'
                            if path != self.world else "SubScene {}")
            (self.repo / (path + ".meta")).write_text(f'MetaFileClass {{ Name "{{{key}}}{path}" }}')
            self.tracked.update([path, path + ".meta"])

    def test_both_directories(self):
        self.assertEqual(check_resources(self.repo, self.tracked, self.index), 2)

    def test_pending_registration(self):
        self.index.guid_paths["1" * 16] = []
        self.index.guid_paths["2" * 16] = []
        with self.assertRaisesRegex(ValueError, "Not indexed") as error:
            check_resources(self.repo, self.tracked, self.index)
        self.assertIn(self.header, str(error.exception))
        self.assertIn(self.world, str(error.exception))

    def test_missing_world_metadata(self):
        self.tracked.remove(self.world + ".meta")
        with self.assertRaisesRegex(ValueError, "Missing tracked resource"):
            check_resources(self.repo, self.tracked, self.index)

    def test_stale_checkout_and_sync(self):
        target = "a" * 40
        with patch("check_mission_publish.subprocess.check_output",
                   side_effect=["dev", "", target, "old"]) as git:
            with self.assertRaisesRegex(ValueError, "differs from GitHub"):
                verify(self.repo, False)
            self.assertEqual(git.call_count, 4)
        with patch("check_mission_publish.subprocess.check_output",
                   side_effect=["dev", "", target, "old", "", "", target,
                                "\0".join(self.tracked), "", target]) as git:
            verify(self.repo, True)
            self.assertIn("--ff-only", git.call_args_list[5].args[0])

    def test_dirty_checkout_never_syncs(self):
        with patch("check_mission_publish.subprocess.check_output", side_effect=["dev", " M modified"]):
            with self.assertRaisesRegex(ValueError, "local changes"):
                verify(self.repo, True)
