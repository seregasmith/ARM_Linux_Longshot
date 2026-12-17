"""Check the Docker setup build's inputs to the AppImage packer and its source payload.

Run the setup commands with stand-ins for Cargo, Rustup and the packer, starting from a
source mount distinct from the copied tree. Run the packer's source copy on a small Git tree.
No Docker, Rust toolchain or game files are needed.

    python -I -B tests/test_docker_setup.py
"""
import os
import re
from pathlib import Path
import subprocess
import tempfile
import unittest

RUN_ALL_SKIP = {"windows": "the Docker setup build uses Bash"}

ROOT = Path(__file__).resolve().parents[1]


class DockerSetupTests(unittest.TestCase):
    def test_nix_setup_pins_resolve_from_the_checkout(self):
        nix = ROOT / "scripts" / "nix" / "default.nix"
        source = nix.read_text(encoding="utf-8")
        pin_files = re.findall(r"builtins\.readFile\s+(\.\./[^\s)]+)", source)
        self.assertTrue(pin_files, "Nix reads the shared build tool pins")
        declared = set()
        for relative in pin_files:
            path = (nix.parent / relative).resolve()
            self.assertTrue(path.is_file(), f"Nix reads missing pin file {relative}")
            declared.update(re.findall(r"^([A-Z0-9_]+)=", path.read_text(encoding="utf-8"), re.M))
        used = set(re.findall(r'\bpin "([A-Z0-9_]+)"', source))
        self.assertTrue(used)
        self.assertEqual(used - declared, set(), "Nix references undefined tool pins")

    def test_appimage_carries_runtime_headers_and_display_font_notices(self):
        source = (ROOT / "scripts/linux/appimage.sh").read_text(encoding="utf-8")
        copy_sources = source[source.index("git ls-files -z --"):source.index("while IFS=")]
        fonts = Path("builder/crates/ui/fonts")
        required = [
            Path("host/posix/arm_setup.h"),
            Path("builder/rt/a64.h"),
            Path("builder/rt/a64_config.h"),
            fonts / "LongshotDisplay-OFL.txt",
            fonts / "LongshotDisplay-SOURCE.md",
        ]
        with tempfile.TemporaryDirectory(prefix="longshot-appimage-sources-") as tmp:
            tree, payload = Path(tmp) / "source", Path(tmp) / "payload"
            tree.mkdir()
            payload.mkdir()
            for path in [Path("LICENSE"), *required]:
                (tree / path).parent.mkdir(parents=True, exist_ok=True)
                (tree / path).write_bytes((ROOT / path).read_bytes())
            subprocess.run(["git", "init", "-q"], cwd=tree, check=True, timeout=10)
            subprocess.run(["git", "add", "--", "LICENSE", *map(str, required)], cwd=tree, check=True, timeout=10)
            subprocess.run(["bash", "-e", "-o", "pipefail", "-c", copy_sources], cwd=tree, env={**os.environ, "T": str(payload)},
                           check=True, timeout=10)
            for path in required:
                with self.subTest(path=path):
                    self.assertTrue((payload / path).is_file(), f"AppImage payload is missing {path}")
                    self.assertEqual((payload / path).read_bytes(), (tree / path).read_bytes())

    def test_rust_build_outputs_reach_the_packer(self):
        source = (ROOT / "build_docker.sh").read_text(encoding="utf-8")
        setup = source.split("# ---- setup:")[1].split("# ---- test")[0]
        commands = setup[setup.index("    case $LONGSHOT_ARCH in"):setup.index("    exit 0")]

        with tempfile.TemporaryDirectory(prefix="longshot-docker-setup-") as tmp:
            root = Path(tmp)
            mounted = root / "mounted"
            copied = root / "work/src"
            mounted.mkdir()
            packer = copied / "scripts/linux/appimage.sh"
            packer.parent.mkdir(parents=True)
            packer.write_text(
                'set -eu\n'
                'test -x "$LONGSHOT_SETUP_BUILDER" || { echo "missing setup builder" >&2; exit 1; }\n'
                'test -f "$LONGSHOT_RUST_TARGET/liblongshot_rs.a"\n'
                'test -f gen/shaders/STAMP\n'
                'mkdir -p build-linux\n'
                'touch build-linux/Longshot-fixture-aarch64.AppImage\n',
                encoding="utf-8",
            )
            (root / "out").mkdir()
            fixture = r'''
set -eu
export LONGSHOT_ARCH=aarch64 LONGSHOT_JOBS=1
s="$FIXTURE/work/setup"
toolchain=/fixture/toolchain
sysroot=/fixture/sysroot
in_shell() { bash -ec "$2"; }
rustup() { :; }
cargo() {
    local target_dir=target profile=release target= package=
    while [ "$#" -gt 0 ]; do
        case "$1" in
            --target-dir) target_dir=$2; shift ;;
            --target) target=$2; shift ;;
            --profile) profile=$2; shift ;;
            -p) package=$2; shift ;;
        esac
        shift
    done
    local dir="$target_dir/$target/$profile"
    mkdir -p "$dir"
    case "$package" in
        gen-shaders) mkdir -p gen/shaders; touch gen/shaders/STAMP ;;
        longshot-builder)
            printf '#!/bin/sh\npwd\n' > "$dir/longshot-builder"
            chmod +x "$dir/longshot-builder" ;;
        longshot-rs) touch "$dir/liblongshot_rs.a" ;;
        *) return 1 ;;
    esac
}
export -f rustup cargo
'''
            script = fixture + commands.replace("/work/", "$FIXTURE/work/").replace("/out/", "$FIXTURE/out/")
            run = subprocess.run(["bash", "-c", 'export FIXTURE="$1"\n' + script, "test", tmp],
                                 cwd=mounted, capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertTrue((root / "out/Longshot-fixture-aarch64.AppImage").is_file())
            self.assertFalse((mounted / "target").exists())


if __name__ == "__main__":
    unittest.main()
