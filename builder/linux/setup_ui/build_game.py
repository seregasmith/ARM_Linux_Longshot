"""Run longshot-builder for the Setup window and forward its progress."""
import argparse
import json
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "assets"))
import shader_dump  # noqa: E402


def say(key, value):
    print(f"@@{key} {value}", flush=True)


def install_launcher(folder):
    """Keep the original shortcut working while the builder starts longshot-game."""
    launcher = folder / "longshot"
    source = Path(__file__).resolve().parents[1] / "longshot"
    if launcher.is_symlink():
        # A link to the game process skips the required builder channel.
        if launcher.readlink() not in (Path("longshot-game"), Path("bin/longshot"), folder.resolve() / "longshot-game"):
            return
    elif launcher.exists():
        if not launcher.is_file():
            return
        with launcher.open("rb") as current:
            if not current.read(64).startswith((b"#!/bin/sh\n# Longshot Setup folder launcher\n",
                                               b"#!/bin/sh\n# The game folder's launcher,")):
                return
    with tempfile.TemporaryDirectory(dir=folder, prefix=".launcher-") as tmp:
        staged = Path(tmp) / "longshot"
        staged.write_bytes(source.read_bytes())
        staged.chmod(0o755)
        staged.replace(launcher)


def build(args, rest):
    if args.shader_dump:
        shader_dump.inspect_dump(args.shader_dump)
    cache = args.out / "cache"
    cache.mkdir(parents=True, exist_ok=True)
    cmd = [args.builder, "dev", "build", "--game", str(args.game), "--out", str(args.out), "--output", "json", *rest]
    if args.shader_dump:
        cmd.append("--no-prepare-shaders")
    report = None
    finished = None
    with shader_dump.cache_lock(cache / ".shader-dump.lock", exclusive=bool(args.shader_dump)):
        with subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace") as child:
            try:
                for line in child.stdout:
                    event = json.loads(line)
                    kind = event["type"]
                    if kind == "stage":
                        say("stage", f"{event['stage']} {event['text']}")
                        if event["stage"] == "shaders":
                            (cache / shader_dump.SOURCE).unlink(missing_ok=True)
                    elif kind == "progress":
                        say("progress", event["fraction"])
                    elif kind == "compile_plan":
                        say("plan", f"{event['changed']} {event['total']}")
                    elif kind == "unit":
                        say("file", f"{event['name']} {event['seconds']} {event['result']}")
                    elif kind == "eta":
                        say("eta", event["seconds"])
                    elif kind == "done":
                        finished = event["folder"]
                        previous = event.get("previous_seconds")
                        say("times", f"{event['seconds']} {event['compile_seconds']} {previous if previous is not None else -1}")
                    elif kind == "error":
                        say("error", event["text"])
                    elif kind == "log" and event["text"].startswith("shader_dump "):
                        report = event["text"].removeprefix("shader_dump ")
                    elif kind == "warning" and args.shader_dump and event["code"] == "shaders_not_prepared":
                        continue
                    elif text := event.get("text"):
                        print(text, flush=True)
            except BaseException:
                child.terminate()
                child.wait()
                raise
        if child.returncode or finished is None:
            return child.returncode or 1
        if args.shader_dump:
            say("stage", "shaders Restoring shader dump")
            shader_dump.restore(args.out, args.shader_dump, already_locked=True,
                                on_progress=lambda n: say("progress", n / 100))
        else:
            if report:
                try:
                    version = (args.out / "longshot_version.txt").read_text(encoding="utf-8").splitlines()
                    name = next((line[8:] for line in version if line.startswith("version=")), "unknown")
                    shader_dump.record_preparation(args.out, report, name)
                except (OSError, ValueError) as error:
                    print(f"Shader dump metadata could not be saved: {error}", flush=True)
            (cache / shader_dump.ACTIVE).unlink(missing_ok=True)
    install_launcher(args.out)
    say("done", finished)
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("builder")
    parser.add_argument("--nup", "--game", dest="game", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--shader-dump", type=Path)
    args, rest = parser.parse_known_args()

    def interrupted(*_):
        raise KeyboardInterrupt

    signal.signal(signal.SIGTERM, interrupted)
    try:
        return build(args, rest)
    except KeyboardInterrupt:
        return 130
    except (OSError, ValueError, KeyError, TypeError, zipfile.BadZipFile) as error:
        say("error", error)
        return 1


if __name__ == "__main__":
    sys.exit(main())
