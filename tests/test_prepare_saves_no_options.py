"""Check the host side of the shader preparation settings guard.

The game now saves settings in Rust. settings_now::tests::shader_preparation_does_not_save_settings
checks the file on disk. Here the host must set the switch before it calls rx_prepare_shaders.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <cstdio>
#include <cstdlib>
#include <cstring>

int rx_prepare_shaders() {
    const char* value = getenv("LONGSHOT_PREPARE_ONLY");
    return value && !strcmp(value, "1");
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        %s
    }
    return getenv("LONGSHOT_PREPARE_ONLY") ? 4 : 2;
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    host = (ROOT / "host/hos_main.c").read_text(encoding="utf-8")
    start = host.index('if (i == 1 && !strcmp(argv[i], "--prepare-shaders")) {')
    end = host.index("\n        }", start) + len("\n        }")
    with tempfile.TemporaryDirectory(prefix="longshot-prepare-options-") as folder:
        src = Path(folder) / "host.cpp"
        exe = Path(folder) / "host.exe"
        src.write_text(HARNESS % host[start:end], encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", str(src), "-o", str(exe)], check=True)
        base = {k: v for k, v in os.environ.items() if k != "LONGSHOT_PREPARE_ONLY"}
        for argv, expected in [(["--prepare-shaders"], 0), ([], 2), (["--trace", "--prepare-shaders"], 2)]:
            run = subprocess.run([str(exe), *argv], env=base, timeout=30)
            if run.returncode != expected:
                raise SystemExit(f"host arguments {argv}: got {run.returncode}, expected {expected}")


if __name__ == "__main__":
    main()
