"""Tests for the commands lock, verify, update and inspect of core/tools/gsp.py.

Run all tool tests from the repository root:

    python3 -m unittest discover -s core-tests/tools -v

Some tests need git. If git is not installed, these tests are skipped.
The tests for check-package are in test_gsp_package.py.
"""

from __future__ import annotations

import json
import os
import shutil
import struct
import subprocess
import unittest

from gsp_test_support import (
    TOOL,
    TempDirTest,
    gsp,
    make_core,
    run_tool,
    sha256,
    snapshot,
    write_files,
)

# --------------------------------------------------------------------------- lock, verify


class LockVerifyTests(TempDirTest):
    def lock(self) -> dict:
        result = run_tool("lock", "--root", self.tmp)
        self.assertEqual(result.returncode, 0, result.stderr)
        return json.loads((self.tmp / "gsp.lock").read_text())

    def verify(self, code: int) -> str:
        result = run_tool("verify", "--root", self.tmp)
        self.assertEqual(result.returncode, code, result.stdout + result.stderr)
        self.assert_no_traceback(result)
        return result.stdout

    def test_lock_writes_sorted_json_with_hashes(self) -> None:
        make_core(self.tmp, "2.0.0")
        result = run_tool("lock", "--root", self.tmp)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("core 2.0.0, 5 files", result.stdout)
        text = (self.tmp / "gsp.lock").read_text()
        lock = json.loads(text)
        self.assertEqual(sorted(lock), ["core_version", "files"])
        self.assertEqual(lock["core_version"], "2.0.0")
        expected = [
            "SPEC.md",
            "VERSION",
            "cpp/include/gsp/gsp.h",
            "cs/Bundle.cs",
            "tools/gsp.py",
        ]
        self.assertEqual(list(lock["files"]), expected)
        self.assertEqual(lock["files"]["SPEC.md"], sha256(b"# Spec\n\nText.\n"))
        self.assertEqual(lock["files"]["VERSION"], sha256(b"2.0.0\n"))
        self.assertEqual(text, json.dumps(lock, indent=2, sort_keys=True) + "\n")
        self.assertNotIn(b"\r", (self.tmp / "gsp.lock").read_bytes())

    def test_verify_passes_after_lock(self) -> None:
        make_core(self.tmp, "2.0.0")
        self.lock()
        out = self.verify(0)
        self.assertEqual(out.strip(), "OK: core 2.0.0, 5 files match gsp.lock")

    def test_root_option_is_permitted_before_the_command(self) -> None:
        make_core(self.tmp, "2.0.0")
        self.assertEqual(run_tool("--root", self.tmp, "lock").returncode, 0)
        result = run_tool("--root", self.tmp, "verify")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("OK: core 2.0.0", result.stdout)

    def test_default_root_is_the_parent_of_the_core_of_the_script(self) -> None:
        plugin = self.tmp / "plugin"
        make_core(plugin, "2.0.0")
        copy = plugin / "core" / "tools" / "gsp.py"
        shutil.copyfile(TOOL, copy)
        shutil.copyfile(
            gsp.gsp_csharp.__file__, copy.with_name("gsp_csharp.py")
        )
        elsewhere = self.tmp / "elsewhere"
        elsewhere.mkdir()
        result = run_tool("lock", cwd=elsewhere, tool=copy)
        self.assertEqual(result.returncode, 0, result.stderr)
        lock = json.loads((plugin / "gsp.lock").read_text())
        self.assertEqual(lock["files"]["tools/gsp.py"], sha256(TOOL.read_bytes()))
        result = run_tool("verify", cwd=elsewhere, tool=copy)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(os.listdir(elsewhere), [])

    def test_verify_reports_modified_missing_and_extra_files(self) -> None:
        core = make_core(self.tmp, "2.0.0")
        self.lock()
        (core / "SPEC.md").write_bytes(b"# Spec\n\nOther text.\n")
        (core / "cs" / "Bundle.cs").unlink()
        write_files(core, {"cpp/src/new.cpp": b"int x;\n"})
        lines = self.verify(1).splitlines()
        self.assertEqual(
            lines[:3],
            ["modified: SPEC.md", "missing: cs/Bundle.cs", "extra: cpp/src/new.cpp"],
        )
        self.assertTrue(lines[-1].startswith("FAILED:"), lines)
        self.assertIn("3 problems", lines[-1])

    def test_skipped_names_are_not_in_the_lock(self) -> None:
        core = make_core(self.tmp, "2.0.0")
        before = self.lock()
        write_files(
            core,
            {
                "tools/__pycache__/gsp.cpython-312.pyc": b"\0\1",
                "tools/stray.pyc": b"\0\2",
                ".DS_Store": b"\0\3",
                "cpp/.DS_Store": b"\0\3",
                "cs/bin/Debug/Core.dll": b"MZ",
                "cs/obj/project.assets.json": b"{}",
                "cpp/build/CMakeCache.txt": b"x",
                "build/out.txt": b"x",
            },
        )
        self.verify(0)
        self.assertEqual(self.lock(), before)

    def test_file_with_the_name_of_a_skipped_directory_is_in_the_lock(self) -> None:
        core = make_core(self.tmp, "2.0.0")
        write_files(core, {"cpp/build": b"a file, not a directory\n"})
        self.assertIn("cpp/build", self.lock()["files"])

    def test_text_file_with_crlf_has_the_hash_of_the_lf_file(self) -> None:
        core = make_core(self.tmp, "2.0.0", {"cpp/a.h": b"line 1\nline 2\n"})
        lock = self.lock()
        self.assertEqual(lock["files"]["cpp/a.h"], sha256(b"line 1\nline 2\n"))
        (core / "cpp" / "a.h").write_bytes(b"line 1\r\nline 2\r\n")
        (core / "VERSION").write_bytes(b"2.0.0\r\n")
        self.verify(0)
        self.assertEqual(self.lock(), lock)

    def test_utf8_text_with_crlf_is_normalized(self) -> None:
        text = "café µm\r\n".encode()
        make_core(self.tmp, "2.0.0", {"notes.md": text})
        expected = sha256(text.replace(b"\r\n", b"\n"))
        self.assertEqual(self.lock()["files"]["notes.md"], expected)

    def test_binary_file_with_crlf_bytes_is_not_normalized(self) -> None:
        with_nul = b"\x00\x01\r\n\x02"
        not_utf8 = b"\xff\xfe\r\nabc"
        files = {"data/a.bin": with_nul, "data/b.bin": not_utf8}
        core = make_core(self.tmp, "2.0.0", files)
        lock = self.lock()
        self.assertEqual(lock["files"]["data/a.bin"], sha256(with_nul))
        self.assertEqual(lock["files"]["data/b.bin"], sha256(not_utf8))
        (core / "data" / "a.bin").write_bytes(with_nul.replace(b"\r\n", b"\n"))
        (core / "data" / "b.bin").write_bytes(not_utf8.replace(b"\r\n", b"\n"))
        out = self.verify(1)
        self.assertIn("modified: data/a.bin", out)
        self.assertIn("modified: data/b.bin", out)

    def test_verify_reports_a_version_mismatch(self) -> None:
        make_core(self.tmp, "2.0.0")
        lock = self.lock()
        lock["core_version"] = "1.9.9"
        (self.tmp / "gsp.lock").write_text(json.dumps(lock))
        out = self.verify(1)
        self.assertIn("core/VERSION is 2.0.0", out)
        self.assertIn("core_version 1.9.9", out)
        self.assertNotIn("modified:", out)

    def test_verify_reports_a_changed_version_file(self) -> None:
        core = make_core(self.tmp, "2.0.0")
        self.lock()
        (core / "VERSION").write_text("2.0.1\n")
        out = self.verify(1)
        self.assertIn("modified: VERSION", out)
        self.assertIn("core/VERSION is 2.0.1", out)

    def test_verify_reports_a_missing_version_file(self) -> None:
        core = make_core(self.tmp, "2.0.0")
        lock = self.lock()
        (core / "VERSION").unlink()
        self.assertEqual(self.verify(1).count("missing: VERSION"), 1)
        del lock["files"]["VERSION"]
        (self.tmp / "gsp.lock").write_text(json.dumps(lock))
        self.assertEqual(self.verify(1).count("missing: VERSION"), 1)

    def test_verify_without_lock_exits_with_2(self) -> None:
        make_core(self.tmp, "2.0.0")
        result = run_tool("verify", "--root", self.tmp)
        self.assertEqual(result.returncode, 2)
        self.assertEqual(result.stdout, "")
        self.assertIn("gsp.lock was not found", result.stderr)
        self.assertIn("update --from", result.stderr)
        self.assertIn("lock' only in the upstream", result.stderr)
        self.assert_no_traceback(result)

    def test_verify_with_a_damaged_lock_exits_with_2(self) -> None:
        make_core(self.tmp, "2.0.0")
        contents = (
            b"{ not json",
            b"[1, 2]",
            b'{"core_version": 2, "files": {}}',
            b'{"core_version": "2", "files": {"a": 1}}',
            b"\xff\xfe not utf-8",
        )
        for content in contents:
            (self.tmp / "gsp.lock").write_bytes(content)
            result = run_tool("verify", "--root", self.tmp)
            self.assertEqual(result.returncode, 2, content)
            self.assert_no_traceback(result)

    def test_root_without_core_exits_with_2(self) -> None:
        for command in ("lock", "verify"):
            (self.tmp / "gsp.lock").write_text('{"core_version": "1", "files": {}}')
            result = run_tool(command, "--root", self.tmp)
            self.assertEqual(result.returncode, 2, command)
            self.assertIn("is not a directory", result.stderr)
        result = run_tool("lock", "--root", self.tmp / "no-such-directory")
        self.assertEqual(result.returncode, 2)

    def test_lock_without_version_file_exits_with_2(self) -> None:
        core = make_core(self.tmp, "2.0.0")
        (core / "VERSION").unlink()
        result = run_tool("lock", "--root", self.tmp)
        self.assertEqual(result.returncode, 2)
        self.assertIn("VERSION", result.stderr)
        self.assertFalse((self.tmp / "gsp.lock").exists())

    @unittest.skipIf(os.name == "nt", "the test needs symbolic links")
    def test_symbolic_link_in_core_is_a_problem(self) -> None:
        core = make_core(self.tmp, "2.0.0")
        self.lock()
        (core / "link.h").symlink_to(core / "SPEC.md")
        (core / "linked-dir").symlink_to(core / "cpp", target_is_directory=True)
        out = self.verify(1)
        self.assertIn("extra: link.h (not a regular file)", out)
        self.assertIn("extra: linked-dir (not a regular file)", out)
        result = run_tool("lock", "--root", self.tmp)
        self.assertEqual(result.returncode, 2)
        self.assertIn("regular files only", result.stderr)

    def test_usage_error_exits_with_2(self) -> None:
        for arguments in ([], ["no-such-command"], ["verify", "--bad-option"]):
            result = run_tool(*arguments)
            self.assertEqual(result.returncode, 2, arguments)
            self.assertIn("usage:", result.stderr)

    def test_help_lists_the_five_commands(self) -> None:
        result = run_tool("--help")
        self.assertEqual(result.returncode, 0)
        for command in ("lock", "verify", "update", "check-package", "inspect"):
            self.assertIn(command, result.stdout)
            self.assertEqual(run_tool(command, "--help").returncode, 0, command)


# --------------------------------------------------------------------------- update

UPGRADING = """\
# Upgrading

Read the section of each version that you pass.

## 3.0.0

Note for three.

## 2.2.0

Rename `Foo` to `Bar`.

```sh
# this comment is not a heading
## 9.9.9 is not a heading
cmake --build build
```

## 2.1.0

Note for two-one.

## 2.0.0

First release of v2.
"""


class UpdateTests(TempDirTest):
    def setUp(self) -> None:
        super().setUp()
        self.upstream = self.tmp / "upstream"
        self.plugin = self.tmp / "plugin"
        make_core(
            self.upstream,
            "2.2.0",
            {
                "UPGRADING.md": UPGRADING.encode(),
                "SPEC.md": b"# Spec\n\nNew text.\n",
                "cpp/src/added.cpp": b"int added;\n",
                "cpp/build/object.o": b"\0obj",
                "tools/__pycache__/gsp.cpython-312.pyc": b"\0pyc",
                ".DS_Store": b"\0",
            },
        )
        (self.upstream / "core" / "cs" / "Bundle.cs").unlink()
        make_core(self.plugin, "2.0.0")
        write_files(self.plugin, {"src/Plugin.cs": b"class Plugin { }\n"})
        self.assertEqual(run_tool("lock", "--root", self.plugin).returncode, 0)

    def update(self, *options: object, code: int = 0) -> str:
        arguments = ["update", "--root", self.plugin, *options]
        if "--from" not in options:
            arguments += ["--from", self.upstream]
        result = run_tool(*arguments)
        self.assertEqual(result.returncode, code, result.stdout + result.stderr)
        self.assert_no_traceback(result)
        return result.stdout + result.stderr

    def assert_verified(self, version: str) -> None:
        result = run_tool("verify", "--root", self.plugin)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn(f"OK: core {version},", result.stdout)

    def test_update_replaces_the_core_and_writes_the_lock(self) -> None:
        out = self.update()
        self.assertIn("core 2.0.0 -> 2.2.0", out)
        self.assertIn("2 files changed, 2 added, 1 removed", out)
        self.assertIn("run the tests of the plugin", out)
        core = self.plugin / "core"
        self.assertEqual((core / "VERSION").read_text(), "2.2.0\n")
        self.assertEqual((core / "SPEC.md").read_bytes(), b"# Spec\n\nNew text.\n")
        self.assertTrue((core / "cpp" / "src" / "added.cpp").is_file())
        self.assertFalse((core / "cs" / "Bundle.cs").exists())
        self.assert_verified("2.2.0")
        lock = json.loads((self.plugin / "gsp.lock").read_text())
        self.assertEqual(lock["core_version"], "2.2.0")
        self.assertEqual(lock["files"]["SPEC.md"], sha256(b"# Spec\n\nNew text.\n"))

    def test_first_install_prints_the_current_upgrade_procedure(self) -> None:
        shutil.rmtree(self.plugin / "core")
        (self.plugin / "gsp.lock").unlink()

        out = self.update()

        self.assertIn("core (none) -> 2.2.0", out)
        self.assertIn("## 2.0.0", out)
        self.assertIn("First release of v2.", out)

    def test_update_does_not_copy_skipped_names(self) -> None:
        self.update()
        core = self.plugin / "core"
        self.assertFalse((core / "cpp" / "build").exists())
        self.assertFalse((core / "tools" / "__pycache__").exists())
        self.assertFalse((core / ".DS_Store").exists())

    def test_update_leaves_no_backup_and_keeps_the_other_files(self) -> None:
        self.update()
        self.assertEqual(sorted(os.listdir(self.plugin)), ["core", "gsp.lock", "src"])
        plugin_file = self.plugin / "src" / "Plugin.cs"
        self.assertEqual(plugin_file.read_bytes(), b"class Plugin { }\n")

    @unittest.skipIf(os.name == "nt", "the test reads POSIX permissions")
    def test_new_core_directory_has_the_usual_permissions(self) -> None:
        reference = self.tmp / "reference"
        reference.mkdir()
        self.update()
        mode = (self.plugin / "core").stat().st_mode & 0o777
        self.assertEqual(mode, reference.stat().st_mode & 0o777)

    def test_update_prints_the_upgrade_notes_between_the_versions(self) -> None:
        out = self.update()
        printed = (
            "## 2.1.0",
            "Note for two-one.",
            "## 2.2.0",
            "Rename `Foo` to `Bar`.",
            "# this comment is not a heading",
            "## 9.9.9 is not a heading",
            "cmake --build build",
        )
        not_printed = (
            "## 3.0.0",
            "Note for three.",
            "## 2.0.0",
            "First release of v2.",
            "Read the section",
        )
        for text in printed:
            self.assertIn(text, out)
        for text in not_printed:
            self.assertNotIn(text, out)
        self.assertLess(out.index("## 2.1.0"), out.index("## 2.2.0"))

    def test_upgrade_notes_compare_versions_as_numbers(self) -> None:
        notes = (
            b"## 2.10.0\n\nNote ten.\n\n## 2.9.0\n\nNote nine.\n\n## 2.8\n\nNote 8.\n"
        )
        files = {"VERSION": b"2.10.0\n", "UPGRADING.md": notes}
        write_files(self.upstream / "core", files)
        (self.plugin / "core" / "VERSION").write_text("2.8.0\n")
        self.assertEqual(run_tool("lock", "--root", self.plugin).returncode, 0)
        out = self.update()
        self.assertIn("core 2.8.0 -> 2.10.0", out)
        self.assertIn("Note nine.", out)
        self.assertIn("Note ten.", out)
        self.assertNotIn("Note 8.", out)
        self.assertLess(out.index("Note nine."), out.index("Note ten."))

    def test_update_refuses_local_edits_without_force(self) -> None:
        core = self.plugin / "core"
        (core / "SPEC.md").write_bytes(b"# Spec\n\nMy local edit.\n")
        write_files(core, {"cpp/mine.h": b"// mine\n"})
        (core / "cs" / "Bundle.cs").unlink()
        before = snapshot(self.plugin)
        out = self.update(code=1)
        self.assertIn("modified: SPEC.md", out)
        self.assertIn("extra: cpp/mine.h", out)
        self.assertIn("missing: cs/Bundle.cs", out)
        self.assertIn("update refused", out)
        self.assertIn("--force", out)
        self.assertEqual(snapshot(self.plugin), before)

    def test_update_with_force_discards_local_edits(self) -> None:
        core = self.plugin / "core"
        (core / "SPEC.md").write_bytes(b"# Spec\n\nMy local edit.\n")
        write_files(core, {"cpp/mine.h": b"// mine\n"})
        out = self.update("--force")
        self.assertIn("modified: SPEC.md", out)
        self.assertIn("extra: cpp/mine.h", out)
        self.assertIn("core 2.0.0 -> 2.2.0", out)
        self.assertFalse((core / "cpp" / "mine.h").exists())
        self.assert_verified("2.2.0")

    def test_dry_run_changes_nothing(self) -> None:
        before = snapshot(self.plugin)
        out = self.update("--dry-run")
        self.assertIn("core 2.0.0 -> 2.2.0", out)
        self.assertIn("2 files changed, 2 added, 1 removed", out)
        self.assertIn("changed: SPEC.md", out)
        self.assertIn("changed: VERSION", out)
        self.assertIn("added: UPGRADING.md", out)
        self.assertIn("added: cpp/src/added.cpp", out)
        self.assertIn("removed: cs/Bundle.cs", out)
        self.assertIn("## 2.1.0", out)
        self.assertIn("dry run", out)
        self.assertNotIn("run the tests", out)
        self.assertEqual(snapshot(self.plugin), before)
        self.assert_verified("2.0.0")

    def test_dry_run_with_local_edits_is_refused_and_changes_nothing(self) -> None:
        (self.plugin / "core" / "SPEC.md").write_bytes(b"edit\n")
        before = snapshot(self.plugin)
        out = self.update("--dry-run", code=1)
        self.assertIn("modified: SPEC.md", out)
        self.assertEqual(snapshot(self.plugin), before)
        out = self.update("--dry-run", "--force")
        self.assertIn("changed: SPEC.md", out)
        self.assertEqual(snapshot(self.plugin), before)

    def test_first_install_needs_no_lock(self) -> None:
        shutil.rmtree(self.plugin / "core")
        (self.plugin / "gsp.lock").unlink()
        out = self.update()
        self.assertIn("core (none) -> 2.2.0", out)
        self.assertIn("0 files changed, 6 added, 0 removed", out)
        self.assertIn("## 2.0.0", out)
        self.assertIn("## 2.1.0", out)
        self.assert_verified("2.2.0")
        self.assertEqual(sorted(os.listdir(self.plugin)), ["core", "gsp.lock", "src"])

    def test_deleted_core_with_lock_is_installed_again(self) -> None:
        shutil.rmtree(self.plugin / "core")
        out = self.update()
        self.assertIn("core 2.0.0 -> 2.2.0", out)
        self.assertNotIn("update refused", out)
        self.assertIn("## 2.1.0", out)
        self.assert_verified("2.2.0")

    def test_core_without_lock_is_refused_without_force(self) -> None:
        (self.plugin / "gsp.lock").unlink()
        before = snapshot(self.plugin)
        out = self.update(code=1)
        self.assertIn("update refused", out)
        self.assertIn("--force", out)
        self.assertEqual(snapshot(self.plugin), before)
        out = self.update("--force")
        self.assertIn("core 2.0.0 -> 2.2.0", out)
        self.assert_verified("2.2.0")

    def test_damaged_lock_exits_with_2_without_force(self) -> None:
        (self.plugin / "gsp.lock").write_text("{ not json")
        before = snapshot(self.plugin)
        out = self.update(code=2)
        self.assertIn("not valid JSON", out)
        self.assertEqual(snapshot(self.plugin), before)
        self.update("--force")
        self.assert_verified("2.2.0")

    def test_second_update_reports_that_the_core_is_up_to_date(self) -> None:
        self.update()
        before = snapshot(self.plugin)
        out = self.update()
        self.assertIn("core 2.2.0 -> 2.2.0", out)
        self.assertIn("0 files changed, 0 added, 0 removed", out)
        self.assertIn("up to date", out)
        self.assertNotIn("## 2.2.0", out)
        self.assertEqual(snapshot(self.plugin), before)

    def test_update_refuses_the_same_core_directory(self) -> None:
        before = snapshot(self.plugin)
        out = self.update("--from", self.plugin, code=2)
        self.assertIn("same directory", out)
        out = self.update("--from", self.plugin, "--ref", "HEAD", "--force", code=2)
        self.assertIn("same directory", out)
        self.assertEqual(snapshot(self.plugin), before)

    @unittest.skipIf(os.name == "nt", "the test needs symbolic links")
    def test_update_refuses_the_same_core_through_a_link(self) -> None:
        link = self.tmp / "link-to-plugin"
        link.symlink_to(self.plugin, target_is_directory=True)
        out = self.update("--from", link, code=2)
        self.assertIn("same directory", out)

    def test_source_without_core_version_exits_with_2(self) -> None:
        empty = self.tmp / "empty"
        empty.mkdir()
        before = snapshot(self.plugin)
        out = self.update("--from", empty, code=2)
        self.assertIn("git", out)
        self.assertEqual(snapshot(self.plugin), before)

    def test_ref_that_looks_like_an_option_exits_with_2(self) -> None:
        before = snapshot(self.plugin)
        out = self.update("--ref=--output=x.tar", code=2)
        self.assertIn("is not a git ref", out)
        self.assertEqual(snapshot(self.plugin), before)

    def test_failed_copy_keeps_the_old_core(self) -> None:
        before = snapshot(self.plugin)
        files = ["VERSION", "no-such-file.txt"]
        with self.assertRaises(FileNotFoundError):
            gsp.install_core(self.plugin, self.upstream / "core", files)
        self.assertEqual(snapshot(self.plugin), before)

    def test_upgrade_notes_helper(self) -> None:
        notes = gsp.upgrade_notes(UPGRADING, "2.0.0", "2.2.0")
        self.assertEqual(len(notes), 2)
        self.assertTrue(notes[0].startswith("## 2.1.0\n"))
        self.assertTrue(notes[1].startswith("## 2.2.0\n"))
        self.assertTrue(notes[1].endswith("```"))
        self.assertEqual(gsp.upgrade_notes(UPGRADING, "2.2.0", "2.2.0"), [])
        self.assertEqual(gsp.upgrade_notes(UPGRADING, "2.2.0", "2.0.0"), [])
        self.assertEqual(len(gsp.upgrade_notes(UPGRADING, "1.0", "v3")), 4)
        text = "## v2.1.0 (2026-12-01)\n\nA\n\n## 2.x\n\nB\n\n## Other\n\nC\n"
        expected = ["## v2.1.0 (2026-12-01)\n\nA"]
        self.assertEqual(gsp.upgrade_notes(text, "2.0", "2.1"), expected)

    def test_version_key_helper(self) -> None:
        self.assertGreater(gsp.version_key("2.10.0"), gsp.version_key("2.9.1"))
        self.assertEqual(gsp.version_key("2.1"), gsp.version_key("2.1.0"))
        self.assertEqual(gsp.version_key("v2.1.3-rc1\n"), (2, 1, 3))
        self.assertLess(gsp.version_key("2"), gsp.version_key("2.0.1"))
        with self.assertRaises(ValueError):
            gsp.version_key("dev")


@unittest.skipUnless(shutil.which("git"), "git is not installed")
class UpdateFromGitTests(TempDirTest):
    """update --ref with a local repository, and update from a git URL."""

    def git(self, *arguments: str) -> None:
        settings = (
            "user.name=Test",
            "user.email=test@example.com",
            "commit.gpgsign=false",
            "tag.gpgsign=false",
            "core.autocrlf=false",
            "core.hooksPath=/dev/null",
        )
        command = ["git", "-C", str(self.upstream)]
        for setting in settings:
            command += ["-c", setting]
        subprocess.run([*command, *arguments], check=True, capture_output=True)

    def setUp(self) -> None:
        super().setUp()
        self.upstream = self.tmp / "upstream"
        self.plugin = self.tmp / "plugin"
        notes = b"## 2.2.0\n\nNote B.\n\n## 2.1.0\n\nNote A.\n"
        make_core(self.upstream, "2.1.0", {"UPGRADING.md": notes})
        self.git("init", "--quiet")
        self.git("add", "-A")
        self.git("commit", "--quiet", "-m", "core 2.1.0")
        self.git("tag", "v2.1.0")
        new_files = {"VERSION": b"2.2.0\n", "cpp/new.h": b"// new in 2.2.0\n"}
        write_files(self.upstream / "core", new_files)
        self.git("add", "-A")
        self.git("commit", "--quiet", "-m", "core 2.2.0")
        # A file that is not committed. An archive or a clone does not have it.
        write_files(self.upstream / "core", {"untracked.txt": b"work in progress\n"})
        make_core(self.plugin, "2.0.0")
        self.assertEqual(run_tool("lock", "--root", self.plugin).returncode, 0)

    def update(self, *options: object, code: int = 0) -> str:
        result = run_tool("update", "--root", self.plugin, *options)
        self.assertEqual(result.returncode, code, result.stdout + result.stderr)
        self.assert_no_traceback(result)
        return result.stdout + result.stderr

    def assert_installed(self, version: str, has_new_file: bool) -> None:
        core = self.plugin / "core"
        self.assertEqual((core / "VERSION").read_text(), f"{version}\n")
        self.assertEqual((core / "cpp" / "new.h").exists(), has_new_file)
        self.assertFalse((core / "untracked.txt").exists())
        self.assertFalse((core / ".git").exists())
        self.assertEqual(run_tool("verify", "--root", self.plugin).returncode, 0)
        self.assertEqual(sorted(os.listdir(self.plugin)), ["core", "gsp.lock"])

    def test_local_directory_with_ref_uses_the_archive_of_the_ref(self) -> None:
        out = self.update("--from", self.upstream, "--ref", "v2.1.0")
        self.assertIn("core 2.0.0 -> 2.1.0", out)
        self.assertIn("Note A.", out)
        self.assertNotIn("Note B.", out)
        self.assert_installed("2.1.0", has_new_file=False)

    def test_local_directory_with_a_commit_as_ref(self) -> None:
        out = self.update("--from", self.upstream, "--ref", "HEAD~1")
        self.assertIn("core 2.0.0 -> 2.1.0", out)
        self.assert_installed("2.1.0", has_new_file=False)

    def test_local_directory_without_ref_uses_the_working_tree(self) -> None:
        out = self.update("--from", self.upstream)
        self.assertIn("core 2.0.0 -> 2.2.0", out)
        self.assertTrue((self.plugin / "core" / "untracked.txt").is_file())

    def test_git_url_is_cloned(self) -> None:
        out = self.update("--from", self.upstream.as_uri())
        self.assertIn("core 2.0.0 -> 2.2.0", out)
        self.assertIn("Note A.", out)
        self.assertIn("Note B.", out)
        self.assert_installed("2.2.0", has_new_file=True)

    def test_git_url_with_ref_clones_the_ref(self) -> None:
        out = self.update("--from", self.upstream.as_uri(), "--ref", "v2.1.0")
        self.assertIn("core 2.0.0 -> 2.1.0", out)
        self.assert_installed("2.1.0", has_new_file=False)

    def test_unknown_ref_exits_with_2_and_changes_nothing(self) -> None:
        before = snapshot(self.plugin)
        for source in (self.upstream, self.upstream.as_uri()):
            out = self.update("--from", source, "--ref", "no-such-ref", code=2)
            self.assertIn("git", out)
            self.assertIn("failed", out)
            self.assertEqual(snapshot(self.plugin), before)

    def test_bad_url_exits_with_2(self) -> None:
        missing = (self.tmp / "no-such-repository").as_uri()
        out = self.update("--from", missing, code=2)
        self.assertIn("failed", out)


# --------------------------------------------------------------------------- inspect

DTYPE_CODES = {
    "f64": (1, "d"),
    "i32": (2, "i"),
    "u8": (3, "B"),
    "i64": (4, "q"),
    "f32": (5, "f"),
}
Entry = tuple


def make_bundle(entries: list[Entry]) -> bytes:
    """Build a bundle as core/SPEC.md, section 3 specifies.

    An entry is (name, dtype name, rows, cols, values in row-major order).
    """
    names = [entry[0].encode() for entry in entries]
    table_end = 16 + 40 * len(entries)
    name_bytes = b"".join(names)
    name_bytes += b"\0" * (-(table_end + len(name_bytes)) % 8)
    data_start = table_end + len(name_bytes)
    table = b""
    blocks = b""
    name_offset = table_end
    for (_, dtype, rows, cols, values), name in zip(entries, names):
        code, letter = DTYPE_CODES[dtype]
        block = struct.pack(f"<{len(values)}{letter}", *values)
        fields = (name_offset, len(name), code, 0, rows, cols, data_start + len(blocks))
        table += struct.pack("<IIIIQQQ", *fields)
        blocks += block + b"\0" * (-len(block) % 8)
        name_offset += len(name)
    header = b"GSPB" + struct.pack("<III", 1, len(entries), 0)
    return header + table + name_bytes + blocks


def text_entry(name: str, text: str) -> Entry:
    """Return a bundle entry for a string: an n x 1 array of u8."""
    data = text.encode()
    return (name, "u8", len(data), 1, list(data))


def patched(bundle: bytes, offset: int, fmt: str, *values: int) -> bytes:
    """Return a copy of the bundle with new values at an offset."""
    data = bytearray(bundle)
    struct.pack_into(fmt, data, offset, *values)
    return bytes(data)


# Offsets of the fields of entry 0.
NAME_OFF, NAME_LEN, DTYPE, ROWS, COLS, DATA_OFF = 16, 20, 24, 32, 40, 48


class InspectTests(TempDirTest):
    def inspect(self, data: bytes, code: int = 0) -> list[str]:
        path = self.tmp / "case.gspb"
        path.write_bytes(data)
        result = run_tool("inspect", path)
        self.assertEqual(result.returncode, code, result.stdout + result.stderr)
        self.assert_no_traceback(result)
        self.assertEqual(result.stderr, "")
        return result.stdout.splitlines()

    def test_empty_bundle(self) -> None:
        data = make_bundle([])
        self.assertEqual(len(data), 16)
        self.assertEqual(self.inspect(data), ["bundle: 0 entries, 16 bytes"])

    def test_entries_are_printed_with_dtype_shape_and_preview(self) -> None:
        data = make_bundle(
            [
                ("V", "f64", 3, 3, [0, 0.5, 1, 1.5, 2, 2.5, 1e-9, 1234567.125, -3]),
                ("F", "i32", 1, 3, [0, 1, 2]),
                ("big", "i64", 1, 2, [2**40, -1234567]),
                ("ratio", "f32", 1, 1, [0.25]),
                ("flag", "u8", 1, 1, [1]),
                text_entry("label", "hello world"),
                ("none", "f64", 0, 3, []),
            ]
        )
        self.assertEqual(len(data) % 8, 0)
        lines = self.inspect(data)
        self.assertEqual(lines[0], f"bundle: 7 entries, {len(data)} bytes")
        rows = [line.split(None, 5) for line in lines[1:]]
        expected = [
            ["V", "f64", "3", "x", "3", "[0, 0.5, 1, 1.5, 2, 2.5, ...]"],
            ["F", "i32", "1", "x", "3", "[0, 1, 2]"],
            ["big", "i64", "1", "x", "2", "[1099511627776, -1234567]"],
            ["ratio", "f32", "1", "x", "1", "[0.25]"],
            ["flag", "u8", "1", "x", "1", "[1]"],
            ["label", "u8", "11", "x", "1", '"hello world"'],
            ["none", "f64", "0", "x", "3", "[]"],
        ]
        self.assertEqual(rows, expected)

    def test_float_values_use_six_significant_digits(self) -> None:
        values = [1 / 3, 1234567.125, 1e-9, float("nan"), float("inf")]
        lines = self.inspect(make_bundle([("x", "f64", 5, 1, values)]))
        expected = "[0.333333, 1.23457e+06, 1e-09, nan, inf]"
        self.assertTrue(lines[1].endswith(expected), lines)

    def test_case_file_line_comes_first(self) -> None:
        data = make_bundle(
            [
                ("in/V", "f64", 1, 3, [1, 2, 3]),
                text_entry("__fn", "example.mesh_centroid"),
                ("out/c", "f64", 1, 3, [1, 2, 3]),
                ("__rtol", "f64", 1, 1, [1e-6]),
            ]
        )
        lines = self.inspect(data)
        self.assertEqual(lines[0], "case file for function example.mesh_centroid")
        self.assertEqual(lines[1], f"bundle: 4 entries, {len(data)} bytes")
        self.assertIn('"example.mesh_centroid"', lines[3])
        self.assertEqual(len(lines), 6)

    def test_fn_entry_that_is_not_text_gives_no_case_file_line(self) -> None:
        lines = self.inspect(make_bundle([("__fn", "i32", 1, 1, [5])]))
        self.assertEqual(lines[0], "bundle: 1 entries, 72 bytes")

    def test_long_text_is_cut_at_60_characters(self) -> None:
        text = "abcdefghij" * 10
        lines = self.inspect(make_bundle([text_entry("message", text)]))
        self.assertTrue(lines[1].endswith(f'"{text[:60]}"...'), lines)

    def test_non_ascii_text_is_shown_as_text(self) -> None:
        lines = self.inspect(make_bundle([text_entry("s", "naïve µm")]))
        self.assertTrue(lines[1].endswith('"naïve µm"'), lines)

    def test_u8_array_that_is_not_text_is_shown_as_numbers(self) -> None:
        data = make_bundle(
            [
                ("control", "u8", 3, 1, [104, 10, 105]),
                ("not_utf8", "u8", 2, 1, [255, 254]),
                ("two_cols", "u8", 2, 2, [104, 105, 106, 107]),
                ("empty", "u8", 0, 1, []),
            ]
        )
        lines = self.inspect(data)
        self.assertTrue(lines[1].endswith("[104, 10, 105]"), lines)
        self.assertTrue(lines[2].endswith("[255, 254]"), lines)
        self.assertTrue(lines[3].endswith("[104, 105, 106, 107]"), lines)
        self.assertTrue(lines[4].endswith('""'), lines)

    def test_name_with_a_control_character_stays_on_one_line(self) -> None:
        lines = self.inspect(make_bundle([("a\nb", "i32", 1, 1, [7])]))
        self.assertEqual(len(lines), 2)
        self.assertIn("a\\nb", lines[1])

    def test_malformed_bundles_exit_with_1(self) -> None:
        good = make_bundle([("ab", "f64", 2, 1, [1.0, 2.0]), ("cd", "i32", 1, 1, [3])])
        cases = {
            "smaller than 16": good[:12],
            "magic": b"GSPX" + good[4:],
            "format version": patched(good, 4, "<I", 2),
            "larger than the bundle": patched(good, 8, "<I", 1000),
            "table of 2 entries": good[:40],
            "name is empty": patched(good, NAME_LEN, "<I", 0),
            "longer than 255": patched(good, NAME_LEN, "<I", 256),
            "name is outside": patched(good, NAME_OFF, "<I", len(good) - 1),
            "two entries have the name": patched(good, 16 + 40, "<I", 16 + 80),
            "dtype 6": patched(good, DTYPE, "<I", 6),
            "dtype 0": patched(good, DTYPE, "<I", 0),
            "overflows 64 bits": patched(good, ROWS, "<QQ", 2**62, 4),
            "not a multiple of 8": patched(good, DATA_OFF, "<Q", 100),
            "data block is outside": patched(good, ROWS, "<Q", 1000),
            "block is outside the bundle": patched(good, DATA_OFF, "<Q", 2**40),
        }
        self.assertEqual(self.inspect(good)[0], f"bundle: 2 entries, {len(good)} bytes")
        for reason, data in cases.items():
            with self.subTest(reason=reason):
                lines = self.inspect(data, code=1)
                self.assertEqual(len(lines), 1, lines)
                self.assertTrue(lines[0].startswith("invalid bundle: "), lines)
                self.assertIn(reason, lines[0])

    def test_empty_array_at_the_end_of_the_bundle_is_valid(self) -> None:
        data = make_bundle([("x", "f64", 0, 0, [])])
        self.assertEqual(struct.unpack_from("<Q", data, DATA_OFF)[0], len(data))
        self.assertEqual(len(self.inspect(data)), 2)
        self.inspect(patched(data, DATA_OFF, "<Q", len(data) + 8), code=1)

    def test_truncated_bundle_is_rejected_at_each_length(self) -> None:
        entries = [text_entry("__fn", "a.b"), ("x", "f64", 2, 2, [1, 2, 3, 4])]
        good = make_bundle(entries)
        for length in range(len(good)):
            with self.assertRaises(gsp.BundleError):
                gsp.read_bundle(good[:length])
        self.assertEqual(len(gsp.read_bundle(good)), 2)

    def test_missing_file_exits_with_2(self) -> None:
        result = run_tool("inspect", self.tmp / "no-such-file.gspb")
        self.assertEqual(result.returncode, 2)
        self.assertEqual(result.stdout, "")
        self.assertTrue(result.stderr.startswith("error: "), result.stderr)
        self.assert_no_traceback(result)


if __name__ == "__main__":
    unittest.main()
