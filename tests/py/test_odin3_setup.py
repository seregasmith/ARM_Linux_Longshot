"""Linux Setup must preserve player choices on a rebuild."""
from pathlib import Path
import runpy
import tempfile
import tomllib
from types import SimpleNamespace
import unittest
from unittest.mock import patch


class OdinSetup(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        home = Path(tmp.name)
        self.out = home / "game"
        self.device = home / "compatible"
        self.device.write_bytes(b"other\0ayn,odin3\0")
        self.hints = home / ".local/share/longshot-odin3/odin3-pipelines.txt"
        self.hints.parent.mkdir(parents=True)
        self.settings = self.out / "profile/settings/settings.toml"
        self.env = self.out / "config/longshot_env.txt"
        self.target = self.env.with_name(self.hints.name)
        self.enterContext(patch.object(Path, "home", return_value=home))
        script = Path(__file__).resolve().parents[2] / "builder/linux/setup_ui/build_game.py"
        self.setup = runpy.run_path(str(script))

    def test_new_with_dump(self):
        self.hints.write_bytes(b"local")
        args = SimpleNamespace(builder="builder", game="input", out=self.out, shader_dump="dump")
        dump = self.setup["shader_dump"]
        with patch.object(dump, "inspect_dump"), patch.object(dump, "restore") as restore, \
                patch("subprocess.Popen") as popen:
            child = popen.return_value.__enter__.return_value
            child.stdout = ['{"type":"done","seconds":1,"compile_seconds":1,"folder":"game"}']
            child.returncode = 0
            defaults = self.setup["odin3_defaults"]
            with patch.dict(self.setup["build"].__globals__, odin3_defaults=lambda out: defaults(out, self.device)):
                self.assertEqual(self.setup["build"](args, []), 0)
                restore.assert_called_once()
                self.assertEqual(self.env.read_bytes(), b"")
                self.assertEqual(self.target.read_bytes(), b"local")
                settings = tomllib.loads(self.settings.read_text())
                self.assertEqual(settings["system/graphics"]["dlss"], "snapdragon-gsr-2")
                self.assertEqual(settings["system/graphics"]["resolution"], 1)
                self.assertEqual(settings["system/detail"]["foliage_distance"], 6)
                self.settings.unlink()
                (self.out / "profile/settings.ini").write_text("legacy")
                self.assertEqual(self.setup["build"](args, []), 0)
                self.assertFalse(self.settings.exists())

    def test_preserve_files(self):
        self.setup["odin3_defaults"](self.out, self.device)
        self.assertFalse(self.target.exists())
        self.hints.write_bytes(b"x" * 1025)
        self.setup["odin3_defaults"](self.out, self.device)
        self.assertFalse(self.target.exists())
        self.hints.write_bytes(b"new")
        for path in (self.settings, self.env, self.target):
            path.write_bytes(b"keep")
        self.setup["odin3_defaults"](self.out, self.device)
        for path in (self.settings, self.env, self.target):
            self.assertEqual(path.read_bytes(), b"keep")

    def test_other_device(self):
        self.device.write_bytes(b"ayn,odin30\0")
        self.setup["odin3_defaults"](self.out, self.device)
        self.assertFalse(self.out.exists())
