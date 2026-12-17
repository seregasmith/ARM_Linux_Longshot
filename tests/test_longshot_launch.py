"""longshot-launch (the AppImage's --play) starts the built game and does not keep the builder's libraries on the path.

python -I -B tests/test_longshot_launch.py
"""
import json
import os
from pathlib import Path
import re
import stat
import sys
import subprocess
import tempfile
import unittest

# (Linux only)
RUN_ALL_SKIP = {"windows": "the Linux launcher, a POSIX shell script"}

ROOT = Path(__file__).resolve().parents[1]
LAUNCH = ROOT / "builder" / "linux" / "longshot-launch"


def game(folder):
    """A built folder: image.bin, the game (it prints where it runs and what it was given)"""
    folder.mkdir(parents=True)
    (folder / "image.bin").write_bytes(b"image")
    exe = folder / "longshot"
    exe.write_text(
        "#!/bin/sh\n"
        "pwd\n"
        "printf 'APPDIR=%s\\n' \"${APPDIR-UNSET}\"\n"
        "printf 'LD_LIBRARY_PATH=%s\\n' \"${LD_LIBRARY_PATH-UNSET}\"\n"
        "printf 'LONGSHOT_TOOLS=%s\\n' \"${LONGSHOT_TOOLS-UNSET}\"\n"
        "printf 'STORE=%s\\n' \"${LONGSHOT_SHADER_STORE-UNSET}\"\n"
        "printf 'PYTHONPATH=%s\\n' \"${PYTHONPATH-UNSET}\"\n"
        "printf 'CHECK=%s\\n' \"${LONGSHOT_NO_UPDATE_CHECK-UNSET}\"\n"
        "printf 'LD_PRELOAD=%s\\n' \"${LD_PRELOAD-UNSET}\"\n"
        "printf 'RX_MARCH=%s RX_CPM=%s\\n' \"${RX_MARCH-UNSET}\" \"${RX_CPM-UNSET}\"\n"
        "echo game-stderr >&2\n",
        encoding="utf-8",
    )
    exe.chmod(exe.stat().st_mode | stat.S_IEXEC)


class LaunchTests(unittest.TestCase):
    def run_launch(self, *args, home, cwd=None, **more):
        e = os.environ.copy()
        e.pop("DISPLAY", None)
        e.pop("WAYLAND_DISPLAY", None)
        e.update(HOME=str(home), APPDIR="/from/the/appimage", APPIMAGE="/tmp/Longshot.AppImage", ARGV0="Longshot", OWD="/old",
                 LD_LIBRARY_PATH="/builder/lib", LONGSHOT_TOOLS="/builder/tools", PYTHONPATH="/builder/python")
        e.update(more)
        return subprocess.run([str(LAUNCH), *args], env=e, cwd=cwd, text=True, capture_output=True, check=False)

    def test_the_folder_starts_longshot_without_the_builders_libraries(self):
        with tempfile.TemporaryDirectory(prefix="longshot-launch-") as tmp:
            folder = Path(tmp) / "100% Games"
            game(folder)
            ran = self.run_launch(str(folder), home=tmp)
        self.assertEqual(ran.returncode, 0, ran.stderr)
        lines = ran.stdout.splitlines()
        self.assertEqual(lines[0], str(folder))
        for line in ("APPDIR=UNSET", "LD_LIBRARY_PATH=UNSET", "LONGSHOT_TOOLS=UNSET", "PYTHONPATH=UNSET", "CHECK=1"):
            self.assertIn(line, lines)
        self.assertNotIn("launcher", lines)

    @unittest.skipUnless(sys.platform == "linux", "uses ELF and /proc")
    def test_steam_preloads_for_this_cpu_and_the_games_own_log(self):
        """(arm64 port) Of Steam's LD_PRELOAD only the libraries for this CPU stay (its x86 ones made the loader print "cannot
        be preloaded" for every program it started); RX_MARCH and RX_CPM, the build's, go; and with a pipe for its stderr, as
        Steam gives it, the game gets none, so that it writes its own logs/longshot_log.txt (host/hos_main.c)"""
        with open("/proc/self/maps", encoding="utf-8") as maps:
            libc = next(line.split()[-1] for line in maps if re.search(r"/libc(\.so|-[0-9.]+\.so)", line))
        with tempfile.TemporaryDirectory(prefix="longshot-launch-") as tmp:
            folder = Path(tmp) / "game"
            game(folder)
            head = bytearray((Path("/bin/sh").resolve()).read_bytes()[:20])
            head[18:20] = b"\x03\x00" if head[18:20] != b"\x03\x00" else b"\x3e\x00"   # (another CPU's: i386, or x86-64)
            other = Path(tmp) / "ubuntu12_32" / "gameoverlayrenderer.so"
            other.parent.mkdir()
            other.write_bytes(bytes(head) + bytes(64))
            ran = self.run_launch(str(folder), home=tmp, **{
                "LD_PRELOAD": "/nowhere/ubuntu12_64/gameoverlayrenderer.so:%s:%s" % (other, libc),
                "RX_MARCH": "armv8.2-a+lse", "RX_CPM": "/builder/cpm"})
        self.assertEqual(ran.returncode, 0, ran.stderr)
        lines = ran.stdout.splitlines()
        self.assertIn("LD_PRELOAD=%s" % libc, lines)
        self.assertIn("RX_MARCH=UNSET RX_CPM=UNSET", lines)
        self.assertNotIn("game-stderr", ran.stderr)
        with tempfile.TemporaryDirectory(prefix="longshot-launch-") as tmp:   # (none for this CPU: none at all)
            folder = Path(tmp) / "game"
            game(folder)
            ran = self.run_launch(str(folder), home=tmp, **{"LD_PRELOAD": "/nowhere/gameoverlayrenderer.so"})
        self.assertIn("LD_PRELOAD=UNSET", ran.stdout.splitlines())

    def test_the_shader_store_switch_reaches_the_game(self):
        # (the game's own switch: kept, as make_game.game_env keeps it for the shaders prepared at the build)
        for store in ("/mnt/fast/shaders", "0"):
            with tempfile.TemporaryDirectory(prefix="longshot-launch-") as tmp:
                folder = Path(tmp) / "Games" / "Longshot"
                game(folder)
                ran = self.run_launch(str(folder), home=tmp, LONGSHOT_SHADER_STORE=store)
            self.assertEqual(ran.returncode, 0, ran.stderr)
            self.assertIn("STORE=" + store, ran.stdout.splitlines())
            self.assertIn("LONGSHOT_TOOLS=UNSET", ran.stdout.splitlines())

    def test_no_folder_is_games_longshot(self):
        with tempfile.TemporaryDirectory(prefix="longshot-launch-") as tmp:
            folder = Path(tmp) / "Games" / "Longshot"
            game(folder)
            ran = self.run_launch(home=tmp)
        self.assertEqual(ran.returncode, 0, ran.stderr)
        self.assertEqual(ran.stdout.splitlines()[0], str(folder))

    def test_a_relative_folder(self):
        with tempfile.TemporaryDirectory(prefix="longshot-launch-") as tmp:
            folder = Path(tmp) / "100% Games"
            game(folder)
            for relative in ("100% Games", "./100% Games"):
                ran = self.run_launch(relative, home=tmp, cwd=tmp)
                self.assertEqual(ran.returncode, 0, ran.stderr)
                self.assertEqual(Path(ran.stdout.splitlines()[0]).resolve(), folder.resolve())

    def test_organized_game_uses_the_builder_channel(self):
        with tempfile.TemporaryDirectory(prefix="longshot-launch-") as tmp:
            folder = Path(tmp) / "game folder"
            (folder / "data").mkdir(parents=True)
            (folder / "data/image.bin").touch()
            (folder / "longshot-game").touch(mode=0o755)
            builder = Path(tmp) / "setup builder"
            builder.write_text('#!/bin/sh\nprintf "%s\\n" "$LONGSHOT_PROFILE" "$@"\n', encoding="utf-8")
            builder.chmod(0o755)
            ran = self.run_launch(str(folder), "game argument", home=tmp, LONGSHOT_SETUP_PLAY_BUILDER=str(builder))
            self.assertEqual(ran.returncode, 0, ran.stderr)
            profile, command, flag, executable, arg = ran.stdout.splitlines()
            self.assertEqual((command, flag, arg), ("game", "--setup", "game argument"))
            self.assertEqual(profile, "")
            self.assertEqual(Path(executable).resolve(), folder.resolve() / "longshot-game")

    def test_setup_installs_longshot_for_direct_and_linked_starts(self):
        with tempfile.TemporaryDirectory(prefix="longshot-folder-") as tmp:
            folder = Path(tmp) / "game folder"
            (folder / "data").mkdir(parents=True)
            (folder / "data/image.bin").touch()
            (folder / "longshot-game").touch(mode=0o755)
            app = Path(tmp) / "Setup = ARM.AppImage"
            app.write_text('#!/bin/sh\n[ "$1" = --play ] || exit 2\nshift\nexec "$LAUNCH" "$@"\n', encoding="utf-8")
            app.chmod(0o755)
            (folder / "longshot_version.txt").write_text(f"version=test\nbuilder={app}\nsource=test\n")
            builder = Path(tmp) / "builder"
            done = json.dumps(dict(type="done", folder=str(folder), seconds=1, compile_seconds=1))
            builder.write_text('#!/bin/sh\nif [ "$1" = game ]; then printf "%s\\n" "$@"; else echo "$DONE"; fi\n')
            builder.chmod(0o755)
            env = dict(os.environ, DONE=done, LAUNCH=str(LAUNCH), LONGSHOT_SETUP_PLAY_BUILDER=str(builder))
            build = [sys.executable, "-I", "-B", str(LAUNCH.parent / "setup_ui/build_game.py"), str(builder),
                     "--nup", "fixture.nup", "--out", str(folder)]
            link = Path(tmp) / "shortcut"
            link.symlink_to(folder / "longshot")
            for entry in [folder / "longshot", link]:
                subprocess.run(build, env=env, check=True, capture_output=True)
                self.assertTrue(os.access(entry, os.X_OK), entry)
                ran = subprocess.run([entry, "one argument"], env=env, cwd=tmp, capture_output=True, text=True, check=True)
                self.assertEqual(ran.stdout.splitlines(), ["game", "--setup", str(folder.resolve() / "longshot-game"),
                                                          "one argument"])
            app.unlink()
            missing = subprocess.run([link], env=env, capture_output=True, text=True)
            self.assertNotEqual(missing.returncode, 0)
            self.assertIn("AppImage", missing.stderr)
            launcher = folder / "longshot"
            launcher.unlink()
            launcher.symlink_to("longshot-game")
            subprocess.run(build, env=env, check=True, capture_output=True)
            self.assertFalse(launcher.is_symlink())
            self.assertEqual((folder / "longshot-game").read_bytes(), b"")
            launcher.write_text("custom launcher")
            subprocess.run(build, env=env, check=True, capture_output=True)
            self.assertEqual(launcher.read_text(), "custom launcher")

    def test_no_game_is_an_error(self):
        with tempfile.TemporaryDirectory(prefix="longshot-launch-") as tmp:
            folder = Path(tmp) / "game"
            game(folder)
            (folder / "longshot").unlink()
            for args in ((), (str(folder),)):
                ran = self.run_launch(*args, home=tmp)
                self.assertNotEqual(ran.returncode, 0)
                self.assertIn("no built game", ran.stderr)
                self.assertNotIn("launcher", ran.stdout)

    def test_play_is_the_builder_appimage(self):
        script = (ROOT / "scripts" / "linux" / "appimage.sh").read_text(encoding="utf-8")
        self.assertNotIn("Longshot-launcher-", script)
        apprun = (ROOT / "builder" / "linux" / "AppRun").read_text(encoding="utf-8")
        self.assertIn("longshot-launch", apprun)
        self.assertIn("Exec=AppRun", script)


if __name__ == "__main__":
    unittest.main()
