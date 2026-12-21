"""Exercise Setup's shader dump with game-free cache files."""

from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

RUN_ALL_SKIP = {"windows": "the Linux Setup AppImage exports under POSIX cache locks"}

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "assets"))
import shader_dump


class ShaderDumpTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.game = self.root / "game"
        self.cache = self.game / "cache"
        self.store = self.root / "store"
        self.store.mkdir()
        mesa = self.cache / "driver" / shader_dump.LAYOUT / ("01" * 16) / "Adreno (TM) 830"
        mesa.mkdir(parents=True)
        for name in ("foz_cache.foz", "foz_cache_idx.foz", "index"):
            (mesa / name).write_bytes(name.encode())
        (self.game / "longshot_shaders.bin").write_bytes(b"seed")
        (self.cache / "longshot_programs.bin").write_bytes(struct.pack("<4sIQ", b"HSP1", 42, 23))
        (self.cache / "longshot_programs.idx").write_bytes(struct.pack("<4sIQ", b"HPIX", 1, 23))
        (self.cache / "longshot_prepared.bin").write_bytes(struct.pack("<Q", 23))
        (self.cache / "longshot_pipelines.bin").write_bytes(b"fixture")
        (self.cache / "longshot_programs.bin.lock").touch()
        (self.store / "spirv.pack").write_bytes(struct.pack("<4sIII", b"LSPK", 1, 42, 0))
        (self.store / "spirv.idx").write_bytes(struct.pack("<4sIII", b"LSPI", 1, 42, 0))
        self.report = f"1\t2\t18\t3\t{'a' * 32}\t{23:016x}\tmost\tHSP1\t{self.store}\tMesa 27.0.0-devel (fixture)"
        shader_dump.record_preparation(self.game, self.report, "fixture")
        self.now = datetime(2026, 11, 23, 13, 15, 44)
        self.stem = "mesa-27.0.0-devel-231126_131544"

    def export(self):
        return shader_dump.export(self.game, self.root, self.now)

    def test_export_manifest_and_collision(self):
        first = self.root / f"{self.stem}.zip"
        first.write_bytes(b"existing dump")
        result = self.export()
        self.assertEqual(result.name, f"{self.stem}_1.zip")
        self.assertEqual(first.read_bytes(), b"existing dump")
        with zipfile.ZipFile(result) as archive:
            manifest = json.loads(archive.read("manifest.json"))
            self.assertEqual(manifest["driver"]["pipeline_cache_uuid"], "a" * 32)
            self.assertEqual(manifest["program_cache"]["store_id"], 42)
            self.assertNotIn("spirv_store_path", manifest)
            entries = {item["path"]: item for item in manifest["files"]}
            self.assertIn("spirv/spirv.pack", entries)
            self.assertIn(f"driver/mesa_shader_cache_sf/{'01' * 16}/Adreno (TM) 830/foz_cache.foz", entries)
            self.assertEqual(set(archive.namelist()), set(entries) | {"manifest.json"})
            for name, item in entries.items():
                data = archive.read(name)
                self.assertEqual(item["sha256"], hashlib.sha256(data).hexdigest())
                self.assertEqual(item["size"], len(data))
                self.assertFalse(name.endswith(".lock"))

    def compressed_store(self, *, index_revision=3):
        (self.cache / "longshot_programs.bin").write_bytes(struct.pack("<4sIQ", b"HSP1", 43, 23))
        (self.store / "spirv.zpack").write_bytes(struct.pack("<4sIII", b"LSPK", 2, 43, 3))
        (self.store / "spirv.zidx").write_bytes(struct.pack("<4sIII", b"LSPI", 2, 43, index_revision))

    def test_compressed_store_export_restore_and_reexport(self):
        self.compressed_store()
        dump = self.export()
        manifest = shader_dump.inspect_dump(dump)
        self.assertEqual(manifest["program_cache"], {"format": "HSP1", "store_id": 43})
        entries = {item["path"] for item in manifest["files"] if item["path"].startswith("spirv/")}
        self.assertEqual(entries, {"spirv/spirv.zpack", "spirv/spirv.zidx"})

        target = self.restore_target()
        shader_dump.restore(target, dump)
        restored = shader_dump.active_cache(target / "cache")
        with zipfile.ZipFile(shader_dump.export(target, self.root, self.now)) as exported:
            for entry in entries:
                original = self.store / Path(entry).name
                self.assertEqual((restored / entry).read_bytes(), original.read_bytes())
                self.assertEqual(exported.read(entry), original.read_bytes())

    def test_refuses_compressed_store_with_mismatched_revisions(self):
        self.compressed_store(index_revision=4)
        with self.assertRaisesRegex(shader_dump.DumpError, "different SPIR-V store"):
            self.export()
        self.assertFalse(list(self.root.glob("*.zip")))

    def test_suffix_limit(self):
        (self.root / f"{self.stem}.zip").touch()
        for n in range(1, 255):
            (self.root / f"{self.stem}_{n}.zip").touch()
        self.assertEqual(self.export().name, f"{self.stem}_255.zip")
        with self.assertRaisesRegex(shader_dump.DumpError, "All 256 names"):
            self.export()
        self.assertFalse(list(self.root.glob("*.part")))

    def test_refuses_running_game_or_wrong_store(self):
        with shader_dump.cache_lock(self.cache / ".shader-dump.lock", exclusive=False):
            with self.assertRaisesRegex(shader_dump.DumpError, "in use"):
                self.export()
        with shader_dump.cache_lock(self.store / "spirv.lock", exclusive=True):
            with self.assertRaisesRegex(shader_dump.DumpError, "in use"):
                self.export()
        (self.store / "spirv.idx").write_bytes(struct.pack("<4sIII", b"LSPI", 1, 41, 0))
        with self.assertRaisesRegex(shader_dump.DumpError, "different SPIR-V store"):
            self.export()
        self.assertFalse(list(self.root.glob("*.zip")))

    def test_refuses_changed_seed_or_missing_metadata(self):
        (self.game / "longshot_shaders.bin").write_bytes(b"changed")
        with self.assertRaisesRegex(shader_dump.DumpError, "seed changed"):
            self.export()
        (self.cache / shader_dump.SOURCE).unlink()
        with self.assertRaisesRegex(shader_dump.DumpError, "no shader export metadata or usable shader preparation stamp"):
            self.export()

    def legacy_install(self, warmed=0x2fa4022748909335):
        (self.cache / shader_dump.SOURCE).unlink()
        (self.game / "longshot_shaders.bin").write_bytes(bytes(range(97)))
        (self.cache / "longshot_prepared.bin").write_bytes(
            struct.pack("<6Q", 23, 14930608981950081792, 97, 0, 0, warmed))
        layout = self.cache / "driver" / shader_dump.LAYOUT
        (layout / ("01" * 16)).rename(layout / ("09" * 16))
        shutil.copytree(layout / ("09" * 16), layout / ("11" * 16))
        logs = self.game / "logs"
        logs.mkdir()
        (logs / "longshot_log.txt").write_text(
            "[hos host] longshot fixture\n"
            "[hos host] vk: policy: facts 1:2, driver id 18, version 0x3 (Mesa 27.0.0-devel (git-fixture)), type 1, not Windows\n"
            f"[hos host] vk: driver shader cache: Mesa's cache in {self.cache}/driver (MESA_SHADER_CACHE_DIR), "
            "layout mesa_shader_cache_sf; RADV info\n"
            f"[hos host] vk: program cache {self.cache}/longshot_programs.bin: 10 program keys kept, 20 KB\n"
            f"[hos host] vk: shader store {self.store}/: 10 SPIR-V blobs, for every game folder\n"
            "[hos host] vk: Compile shaders: Most (compile_shaders in longshot_options.ini)\n"
            "[hos host] vk: start-up: the shaders took 3.4 s\n",
            encoding="utf-8",
        )

    def test_exports_older_install_with_verified_driver_and_seed(self):
        self.legacy_install()
        with zipfile.ZipFile(self.export()) as archive:
            manifest = json.loads(archive.read("manifest.json"))
            self.assertEqual(manifest["driver"]["pipeline_cache_uuid"], "09" * 16)
            self.assertEqual(manifest["shader_seed_sha256"], hashlib.sha256(bytes(range(97))).hexdigest())
            self.assertIs(manifest["shader_settings"]["robust_buffers"], False)
        self.assertFalse((self.cache / shader_dump.SOURCE).exists())
        (self.game / "longshot_shaders.bin").write_bytes(bytes(reversed(range(97))))
        with self.assertRaisesRegex(shader_dump.DumpError, "seed changed"):
            self.export()

    def test_recovers_export_from_current_turnip_log(self):
        self.legacy_install()
        log = self.game / "logs/longshot_log.txt"
        log.write_text(log.read_text().replace("facts 1:2,", "facts 1:2 (arch unknown),"), encoding="utf-8")
        manifest = shader_dump.inspect_dump(self.export())
        self.assertEqual(manifest["driver"]["pipeline_cache_uuid"], "09" * 16)

    def test_recipe_3_export_and_steam_driver(self):
        # Renderer recipe 3, no libraries, UUID 09 repeated 16 times.
        self.legacy_install(warmed=0x8fa9561ef25ad6a4)
        matching, probe = self.driver_fixture("prepared.json", "1 2 18 3 " + "09" * 16)
        other, _ = self.driver_fixture("also cached.json", "1 2 18 3 " + "11" * 16)
        with self.subTest("export"):
            self.run_apprun("--dump-shaders", self.game)
            archive = next(self.root.glob("mesa-*.zip"))
            self.assertEqual(shader_dump.inspect_dump(archive)["driver"]["pipeline_cache_uuid"], "09" * 16)
        with self.subTest("driver"):
            self.assertEqual(shader_dump.steam_driver(self.game, probe, manifests=(other, matching)), matching)

    def test_unknown_recipe_does_not_match(self):
        self.legacy_install(warmed=0xefaeaa169c251a13)
        with self.assertRaisesRegex(shader_dump.DumpError, "could not match"):
            self.export()

    def test_legacy_install_requires_a_completed_launch_from_the_prepared_driver(self):
        self.legacy_install()
        log = self.game / "logs" / "longshot_log.txt"
        log.write_text(log.read_text().replace("version 0x3", "version 0x4"), encoding="utf-8")
        with self.assertRaisesRegex(shader_dump.DumpError, "could not match"):
            self.export()

    def run_apprun(self, *args, driver=None, probe=None, status=0):
        source = Path(__file__).resolve().parents[1]
        appdir = self.root / "unpacked"
        tools = appdir / "usr/share/longshot/assets"
        tools.mkdir(parents=True)
        shutil.copyfile(source / "assets/shader_dump.py", tools / "shader_dump.py")
        python = appdir / "usr/python/bin/python3"
        python.parent.mkdir(parents=True)
        python.symlink_to(sys.executable)
        apprun = appdir / "AppRun"
        shutil.copyfile(source / "builder/linux/AppRun", apprun)
        env = dict(os.environ, APPIMAGE=str(self.root / "Setup.AppImage"))
        if probe is not None:
            bin_dir = appdir / "usr/bin"
            bin_dir.mkdir()
            shutil.copyfile(probe, bin_dir / "longshot-vulkan-driver")
            (bin_dir / "longshot-vulkan-driver").chmod(0o755)
            env["VK_DRIVER_FILES"] = str(driver)
        result = subprocess.run(["sh", str(apprun), *(str(arg) for arg in args)], capture_output=True, text=True,
                                env=env)
        self.assertEqual(result.returncode, status, result.stdout + result.stderr)
        return result.stdout

    def test_apprun_exports_beside_image_without_build_tools(self):
        output = self.run_apprun("--dump-shaders", self.game)
        self.assertEqual([p.parent for p in self.root.glob("mesa-27.0.0-devel-*.zip")], [self.root])
        self.assertIn("@@done", output)

    def restore_target(self):
        target = self.root / "restore-target"
        (target / "bin").mkdir(parents=True)
        (target / "bin/longshot").write_bytes(shader_dump.RUNTIME_MAGIC.encode("ascii"))
        (target / "longshot_shaders.bin").write_bytes(b"seed")
        (target / "longshot_options.ini").write_bytes(b"player settings")
        (target / "cache").mkdir()
        (target / "cache/longshot_pipelines.bin").write_bytes(b"previous cache")
        return target

    def rewrite_dump(self, dump, edit):
        with zipfile.ZipFile(dump) as original:
            entries = {name: original.read(name) for name in original.namelist()}
        manifest = json.loads(entries.pop("manifest.json"))
        edit(manifest, entries)
        with zipfile.ZipFile(dump, "w") as archive:
            archive.writestr("manifest.json", json.dumps(manifest))
            for name, data in entries.items():
                archive.writestr(name, data)

    def test_restore_round_trip_preserves_settings_and_previous_cache(self):
        shader_dump.record_preparation(self.game, self.report.replace("\tMesa ", "\t0\tMesa "), "fixture")
        dump = self.export()
        target = self.restore_target()
        (target / "longshot_version.txt").write_text("version=different-setup-build\n", encoding="utf-8")
        manifest = shader_dump.inspect_dump(dump)
        self.assertEqual(manifest["driver"]["mesa_version"], "27.0.0-devel")
        self.assertEqual(manifest["longshot_version"], "fixture")
        self.assertIs(manifest["shader_settings"]["robust_buffers"], False)
        self.assertEqual(shader_dump.restore(target, dump), "27.0.0-devel")
        restored = shader_dump.active_cache(target / "cache")
        self.assertEqual((target / "longshot_options.ini").read_bytes(), b"player settings")
        self.assertEqual((target / "cache/longshot_pipelines.bin").read_bytes(), b"previous cache")
        self.assertEqual((restored / shader_dump.RUNTIME).read_text().splitlines()[-1], "off")
        with zipfile.ZipFile(dump) as archive:
            for name in archive.namelist():
                if name != "manifest.json":
                    self.assertEqual((restored / shader_dump.member_target(name)).read_bytes(), archive.read(name))
        output = shader_dump.export(target, self.root, self.now)
        with zipfile.ZipFile(output) as archive:
            self.assertEqual(archive.read("longshot/longshot_pipelines.bin"), b"fixture")

    def test_restore_accepts_archives_without_robust_buffers_metadata(self):
        dump = self.export()
        target = self.restore_target()
        shader_dump.restore(target, dump)
        restored = shader_dump.active_cache(target / "cache")
        self.assertEqual(len((restored / shader_dump.RUNTIME).read_text().splitlines()), 3)

    def test_restore_checks_shader_translator_independent_of_setup_version(self):
        translator = "1234567890abcdef"
        dump = self.export()
        self.rewrite_dump(dump, lambda manifest, _: manifest.update(shader_translator=translator))
        target = self.restore_target()
        executable = target / "bin/longshot"
        capability = executable.read_bytes()
        executable.write_bytes(capability + b"\0longshot-shader-translator=abcdef1234567890\0")
        for built_by_setup in (False, True):
            with self.subTest(built_by_setup=built_by_setup):
                with self.assertRaisesRegex(shader_dump.DumpError, "different Longshot shader translator"):
                    shader_dump.restore(target, dump, built_by_setup=built_by_setup)
                self.assertEqual(shader_dump.active_cache(target / "cache"), target / "cache")
                self.assertFalse(list((target / "cache").glob("shader-dump-*")))

        executable.write_bytes(capability + f"\0longshot-shader-translator={translator}\0".encode("ascii"))
        self.assertEqual(shader_dump.restore(target, dump), "27.0.0-devel")
        copy = shader_dump.export(target, self.root, self.now)
        self.assertEqual(shader_dump.inspect_dump(copy)["shader_translator"], translator)

    def test_preparation_records_shader_translator(self):
        translator = "1234567890abcdef"
        report = self.report.replace("\tMesa ", f"\t0\ttranslator={translator}\tMesa ")
        shader_dump.record_preparation(self.game, report, "earlier-setup")
        self.assertEqual(shader_dump.inspect_dump(self.export())["shader_translator"], translator)

    def test_native_restore_checks_live_stamp_before_activation(self):
        target = self.restore_target()
        (target / "data").mkdir()
        (target / "data/longshot-builder").touch()
        exe = target / "longshot"
        exe.write_bytes(b"longshot-shader-dump-v1\0longshot-dump-check-v1\0")
        (target / "longshot_vk.so").write_bytes(b"longshot-dump-check-v1\0longshot-shader-translator=1234567890abcdef\0")
        dump = self.export()
        self.rewrite_dump(dump, lambda manifest, _: manifest.update(shader_translator="1234567890abcdef"))
        pointer = target / "cache" / shader_dump.ACTIVE
        pointer.write_text("shader-dump-" + "0" * 32 + "\n")
        old = pointer.read_bytes()
        with patch.object(shader_dump, "renderer_stamp", return_value="d1a6e1251c344488"):
            with self.assertRaisesRegex(shader_dump.DumpError, "0000000000000017.*d1a6e1251c344488"):
                shader_dump.restore(target, dump)
            self.assertEqual(pointer.read_bytes(), old)
            self.assertFalse(list(pointer.parent.glob("shader-dump-*")))
            self.assertIn("d1a6e1251c344488", (target / "diagnostics/logs/shader-dump.log").read_text())
            with self.assertRaisesRegex(shader_dump.DumpError, "d1a6e1251c344488"):
                shader_dump.inspect_dump(dump, game=target)
        with patch.object(shader_dump, "renderer_stamp", return_value="0000000000000017"):
            self.assertEqual(shader_dump.restore(target, dump), "27.0.0-devel")
            self.assertNotEqual(pointer.read_bytes(), old)

    def test_setup_checks_the_device_and_renderer_even_without_a_translator_field(self):
        dump = self.export()
        target = self.restore_target()
        (target / "data").mkdir()
        for name in ("longshot", "longshot_vk.so"):
            (target / name).write_bytes(b"longshot-shader-dump-v1\0longshot-dump-check-v1\0")
        driver, probe = self.driver_fixture("turnip.json", "1 2 18 3 " + "a" * 32)
        builder = target / "data/longshot-builder"
        builder.write_text(
            '#!/bin/sh\nset -eu\n'
            '[ "$1" = game ] && [ "$2" = "$PWD/longshot" ] && [ "$3" = --prepare-shaders ] || exit 4\n'
            '[ "$4" = --check-shader-dump ] && [ "$5" = auto ] || exit 5\n'
            '[ "$VK_DRIVER_FILES" = "$VK_ICD_FILENAMES" ] && [ -d "$LONGSHOT_SHADER_CACHE" ] || exit 6\n'
            'echo "@@dump_stamp d1a6e1251c344488 1 2 18 3 aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"\n')
        builder.chmod(0o755)
        output = self.run_apprun("--inspect-shader-dump", dump, target, driver=driver, probe=probe, status=1)
        self.assertIn("@@error Shader cache stamp 0000000000000017 differs", output)
        self.assertNotIn("@@done", output)
        self.assertFalse(list((target / "cache").glob(".check-dump-*")))

    def test_restore_retains_robust_buffers_on_and_rejects_invalid_metadata(self):
        dump = self.export()
        self.rewrite_dump(dump, lambda manifest, _: manifest["shader_settings"].update(robust_buffers=True))
        target = self.restore_target()
        shader_dump.restore(target, dump)
        restored = shader_dump.active_cache(target / "cache")
        self.assertEqual((restored / shader_dump.RUNTIME).read_text().splitlines()[-1], "on")
        self.rewrite_dump(dump, lambda manifest, _: manifest["shader_settings"].update(robust_buffers=1))
        with self.assertRaisesRegex(shader_dump.DumpError, "Robust buffers"):
            shader_dump.restore(target, dump)
        self.assertEqual(shader_dump.active_cache(target / "cache"), restored)

    def test_apprun_restores_without_build_tools(self):
        dump = self.export()
        target = self.restore_target()
        output = self.run_apprun("--restore-shaders", target, dump)
        self.assertIn("@@done 27.0.0-devel", output)
        self.assertTrue((target / "cache" / shader_dump.ACTIVE).is_file())

    def driver_fixture(self, name, identification):
        manifest = self.root / name
        manifest.write_text(identification + "\n", encoding="ascii")
        probe = self.root / "probe"
        probe.write_text('#!/bin/sh\n[ "$VK_DRIVER_FILES" = "$VK_ICD_FILENAMES" ] && cat "$VK_DRIVER_FILES"\n')
        probe.chmod(0o755)
        return manifest, probe

    def test_steam_driver_uses_the_restored_cache_and_exact_device_identity(self):
        target = self.restore_target()
        shader_dump.restore(target, self.export())
        wanted, probe = self.driver_fixture("devel driver.json", "1 2 18 3 " + "a" * 32)
        wrong_uuid, _ = self.driver_fixture("updated devel.json", "1 2 18 3 " + "b" * 32)
        wrong_device, _ = self.driver_fixture("other device.json", "1 3 18 3 " + "a" * 32)
        wrong_version, _ = self.driver_fixture("other version.json", "1 2 18 4 " + "a" * 32)
        wrong = (wrong_uuid, wrong_device, wrong_version)
        self.assertEqual(shader_dump.steam_driver(target, probe, manifests=(*wrong, wanted)), wanted)
        with self.assertRaisesRegex(shader_dump.DumpError, "No installed driver matches.*Turnip Mesa 27.0.0-devel"):
            shader_dump.steam_driver(target, probe, manifests=wrong)
        self.assertIn(f"@@done {wanted}\n", self.run_apprun("--steam-driver", target, driver=wanted, probe=probe))

    def test_steam_driver_uses_the_latest_prepared_cache(self):
        self.legacy_install()
        matching, probe = self.driver_fixture("prepared.json", "1 2 18 3 " + "09" * 16)
        other, _ = self.driver_fixture("also cached.json", "1 2 18 3 " + "11" * 16)
        self.assertEqual(shader_dump.steam_driver(self.game, probe, manifests=(other, matching)), matching)
        (self.cache / "longshot_prepared.bin").unlink()
        self.assertIsNone(shader_dump.steam_driver(self.game, probe, manifests=(other, matching)))

    def test_bad_payload_and_cancellation_preserve_active_cache(self):
        dump = self.export()
        target = self.restore_target()
        shader_dump.restore(target, dump)
        previous = shader_dump.active_cache(target / "cache")

        def cancel(_):
            raise KeyboardInterrupt

        with self.assertRaises(KeyboardInterrupt):
            shader_dump.restore(target, dump, on_progress=cancel)
        with self.assertRaisesRegex(shader_dump.DumpError, "in use"):
            with shader_dump.cache_lock(target / "cache/.shader-dump.lock", exclusive=False):
                shader_dump.restore(target, dump)
        self.rewrite_dump(dump, lambda manifest, entries: entries.update({"longshot/longshot_pipelines.bin": b"damaged"}))
        with self.assertRaisesRegex(shader_dump.DumpError, "failed validation"):
            shader_dump.restore(target, dump)
        self.assertEqual(shader_dump.active_cache(target / "cache"), previous)
        self.assertEqual(list((target / "cache").glob("shader-dump-*")), [previous])

    def test_refuses_path_traversal_in_inventory(self):
        dump = self.export()
        target = self.restore_target()

        def add_escape(manifest, entries):
            path = "longshot/../longshot_options.ini"
            entries[path] = b"bad"
            manifest["files"].append({"path": path, "size": 3, "sha256": hashlib.sha256(b"bad").hexdigest()})

        self.rewrite_dump(dump, add_escape)
        with self.assertRaisesRegex(shader_dump.DumpError, "Unexpected file"):
            shader_dump.restore(target, dump)
        self.assertEqual((target / "longshot_options.ini").read_bytes(), b"player settings")

    def test_refuses_incompatible_seed_or_executable(self):
        dump = self.export()
        target = self.restore_target()
        (target / "longshot_shaders.bin").write_bytes(b"other seed")
        with self.assertRaisesRegex(shader_dump.DumpError, "different game shader seed"):
            shader_dump.restore(target, dump)
        (target / "bin/longshot").write_bytes(b"old executable")
        with self.assertRaisesRegex(shader_dump.DumpError, "executable in the selected game folder"):
            shader_dump.restore(target, dump)
        self.assertFalse((target / "cache" / shader_dump.ACTIVE).exists())

    def test_builder_restore_does_not_scan_the_executable_it_just_built(self):
        dump = self.export()
        target = self.restore_target()
        (target / "bin/longshot").write_bytes(b"freshly built executable without incidental parser strings")
        self.assertEqual(shader_dump.restore(target, dump, built_by_setup=True), "27.0.0-devel")
        self.assertTrue((target / "cache" / shader_dump.ACTIVE).is_file())


if __name__ == "__main__":
    unittest.main()
