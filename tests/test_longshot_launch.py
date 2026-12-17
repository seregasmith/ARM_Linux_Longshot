"""longshot-launch (the AppImage's --play) starts the built game and does not keep the builder's libraries on the path.

python -I -B tests/test_longshot_launch.py
"""
import os
from pathlib import Path
import re
import shutil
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
            (folder / "longshot").touch(mode=0o755)  # Previous Setup's script would start --play again.
            builder = Path(tmp) / "setup builder"
            builder.write_text('#!/bin/sh\nprintf "%s\\n" "$LONGSHOT_PROFILE" "$@"\n', encoding="utf-8")
            builder.chmod(0o755)
            ran = self.run_launch(str(folder), "game argument", home=tmp, LONGSHOT_SETUP_PLAY_BUILDER=str(builder))
            self.assertEqual(ran.returncode, 0, ran.stderr)
            profile, command, flag, executable, arg = ran.stdout.splitlines()
            self.assertEqual((command, flag, arg), ("game", "--setup", "game argument"))
            self.assertEqual(profile, "")
            self.assertEqual(Path(executable).resolve(), folder.resolve() / "longshot-game")

    @unittest.skipUnless(sys.platform == "linux" and shutil.which("clang"), "Linux /proc and Clang")
    def test_arm_direct_link_and_play_use_the_local_builder_and_log_startup_errors(self):
        with tempfile.TemporaryDirectory(prefix="longshot-launch-") as tmp:
            root = Path(tmp).resolve()
            folder = root / "game folder"
            (folder / "data").mkdir(parents=True)
            (folder / "data/image.bin").touch()
            exe = folder / "longshot"
            source = """
                #include "arm_setup.h"
                int main(int argc, char **argv) {
                    if (!getenv("LONGSHOT_BUILDER_CHANNEL")) return setup_direct_start(argc, argv);
                    if (argc != 2 || !getenv("LONGSHOT_PROFILE")) return 2;
                    puts(argv[0]);
                    puts(argv[1]);
                    return 0;
                }
            """
            subprocess.run(["clang", "-std=gnu11", "-Wall", "-Werror", "-I", ROOT / "host/posix",
                            "-x", "c", "-", "-o", exe], input=source, text=True, check=True)
            link = root / "shortcut"
            link.symlink_to(exe)
            env = os.environ.copy()
            env.pop("LONGSHOT_BUILDER_CHANNEL", None)
            failed = subprocess.run([link], cwd=root, env=env, capture_output=True, timeout=10)
            self.assertNotEqual(failed.returncode, 0)
            log = folder / "diagnostics/logs/launch.log"
            self.assertIn("cannot start data/longshot-builder", log.read_text())
            helper = folder / "data/longshot-builder"
            helper.write_text('#!/bin/sh\nset -eu\n[ "$1" = game ] && [ "$2" = --setup ] || exit 3\n'
                              '[ -f data/image.bin ] || exit 4\nshift 2\n'
                              'export LONGSHOT_BUILDER_CHANNEL=test LONGSHOT_PROFILE=profile\nexec "$@"\n')
            helper.chmod(0o755)
            for command in ([exe], [link], [LAUNCH, folder]):
                ran = subprocess.run([*command, "game argument"], cwd=root, env=env, text=True,
                                     capture_output=True, timeout=10)
                self.assertEqual(ran.returncode, 0, log.read_text())
                self.assertEqual(ran.stdout.splitlines(), [str(exe), "game argument"])
            self.assertEqual(log.read_text().count("starting the local builder"), 4)

            # Steam starts the same executable directly, with no executable shell script beside it.
            (folder / "config").mkdir()
            manifest = root / "Turnip driver's folder" / "icd.aarch64.json"
            manifest.parent.mkdir()
            manifest.touch()
            selection = folder / "config/steam-driver"
            selection.write_text(str(manifest) + "\n")
            helper.write_text('#!/bin/sh\n'
                              'printf "%s\\n" "$VK_DRIVER_FILES" "$VK_ICD_FILENAMES" "${HOS_FILE_LOG-unset}" '
                              '"${VK_LOADER_DRIVERS_SELECT-unset}" "${VK_LOADER_DRIVERS_DISABLE-unset}" "$DISPLAY"\n')
            env.update(SteamAppId="4240520501", HOS_FILE_LOG="1", DISPLAY=":4", VK_DRIVER_FILES="system",
                       VK_ICD_FILENAMES="system", VK_LOADER_DRIVERS_SELECT="other", VK_LOADER_DRIVERS_DISABLE="*")
            def start():
                return subprocess.run([exe], cwd=root, env=env, text=True, capture_output=True,
                                      check=True, timeout=10).stdout.splitlines()
            self.assertEqual(start(), [str(manifest), str(manifest), "unset", "unset", "unset", ":4"])
            selection.write_text("/invalid.json\nextra line\n")
            self.assertEqual(start()[:2], ["system", "system"])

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
