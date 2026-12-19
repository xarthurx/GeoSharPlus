"""Tests for the command check of core/tools/gsp.py.

The tests use --dry-run, or a repository in which the first step fails. They do
not start cmake or dotnet.
"""

from __future__ import annotations

import json
import os
import shlex
import sys
import time
import unittest

from gsp_test_support import TempDirTest, gsp, make_core, run_tool, write_files

PROPS = b"<Project><PropertyGroup><GspNativeName>FooNative</GspNativeName></PropertyGroup></Project>\n"


class CheckTests(TempDirTest):
    def dry_run(self) -> str:
        result = run_tool("check", "--dry-run", "--root", self.tmp)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assert_no_traceback(result)
        return result.stdout

    def test_plugin_repository_has_the_plugin_steps_only(self) -> None:
        make_core(self.tmp, "2.0.0")
        write_files(self.tmp, {"Directory.Build.props": PROPS})
        output = self.dry_run()
        preset = "windows" if sys.platform == "win32" else "macos"
        platform = "win" if sys.platform == "win32" else "mac"
        self.assertIn("step 1/8: core/ agrees with gsp.lock", output)
        self.assertIn("step 5/8: interface listing is current", output)
        self.assertIn(f"cmake --preset {preset}", output)
        self.assertIn(f"ctest --preset {preset}", output)
        self.assertIn("dotnet test", output)
        self.assertIn("-c Release", output)
        self.assertIn(f"--require {platform} --native FooNative", output)
        self.assertNotIn("core tests", output)
        self.assertIn("8 steps listed. No step ran.", output)

    def test_upstream_repository_also_has_the_core_test_steps(self) -> None:
        make_core(self.tmp, "2.0.0")
        write_files(
            self.tmp,
            {"Directory.Build.props": PROPS, "core-tests/cpp/CMakeLists.txt": b""},
        )
        output = self.dry_run()
        for title in (
            "core tests, C++: configure",
            "core tests, C++: build",
            "core tests, C++: run",
            "core tests, tool",
            "core tests, C#",
        ):
            self.assertIn(title, output)
        self.assertIn("13 steps listed. No step ran.", output)

    def test_directory_properties_select_other_folders(self) -> None:
        make_core(self.tmp, "2.0.0")
        props = (
            b"<Project><PropertyGroup>\n"
            b"  <GspNativeName> IgMeshNative </GspNativeName>\n"
            b"  <GspPluginDir>igm</GspPluginDir>\n"
            b"  <GspTestsDir>igm.Tests</GspTestsDir>\n"
            b"  <GspNativeSourceDir>cpp</GspNativeSourceDir>\n"
            b"</PropertyGroup></Project>\n"
        )
        write_files(self.tmp, {"Directory.Build.props": props})
        output = self.dry_run()
        self.assertIn("--native IgMeshNative", output)
        self.assertIn(str(self.tmp / "igm.Tests"), output)
        # The tool prints a command with the quotes of shlex.join. A Windows path gets quotes.
        build = ["dotnet", "build", str(self.tmp / "igm"), "-c", "Release"]
        self.assertIn(shlex.join(build), output)

    def test_missing_properties_file_is_a_usage_error(self) -> None:
        make_core(self.tmp, "2.0.0")
        result = run_tool("check", "--root", self.tmp)
        self.assertEqual(result.returncode, 2)
        self.assertIn("Directory.Build.props was not found", result.stderr)
        self.assert_no_traceback(result)

    def test_missing_native_name_is_a_usage_error(self) -> None:
        make_core(self.tmp, "2.0.0")
        write_files(self.tmp, {"Directory.Build.props": b"<Project></Project>\n"})
        result = run_tool("check", "--dry-run", "--root", self.tmp)
        self.assertEqual(result.returncode, 2)
        self.assertIn("does not set GspNativeName", result.stderr)

    def test_the_first_failed_step_stops_the_check(self) -> None:
        # The core has a modified file, so the step verify fails. No later step runs.
        make_core(self.tmp, "2.0.0")
        write_files(self.tmp, {"Directory.Build.props": PROPS})
        self.assertEqual(run_tool("lock", "--root", self.tmp).returncode, 0)
        (self.tmp / "core" / "SPEC.md").write_bytes(b"# Spec\n\nChanged.\n")
        result = run_tool("check", "--root", self.tmp)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("modified: SPEC.md", result.stdout)
        self.assertIn(
            "FAILED: step 1/8: core/ agrees with gsp.lock (exit code 1)", result.stdout
        )
        self.assertNotIn("step 2/8", result.stdout)
        self.assert_no_traceback(result)


class RecordVariableTests(TempDirTest):
    """A test run with GSP_RECORD_DIR skips the generic tests. check must not accept it."""

    def test_the_record_variable_stops_the_check_before_the_first_step(self) -> None:
        make_core(self.tmp, "2.0.0")
        write_files(self.tmp, {"Directory.Build.props": PROPS})
        record = {"GSP_RECORD_DIR": str(self.tmp / "cases")}
        result = run_tool("check", "--root", self.tmp, env=record)
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("GSP_RECORD_DIR is set", result.stderr)
        self.assertNotIn("== step", result.stdout)
        self.assert_no_traceback(result)

    def test_a_dry_run_lists_the_steps_with_the_record_variable(self) -> None:
        make_core(self.tmp, "2.0.0")
        write_files(self.tmp, {"Directory.Build.props": PROPS})
        record = {"GSP_RECORD_DIR": str(self.tmp / "cases")}
        result = run_tool("check", "--dry-run", "--root", self.tmp, env=record)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("== step 1/", result.stdout)

    def test_the_build_steps_give_a_job_count(self) -> None:
        # "--parallel" without a number is "make -j" with a Makefile generator: no limit.
        make_core(self.tmp, "2.0.0")
        write_files(
            self.tmp,
            {"Directory.Build.props": PROPS, "core-tests/cpp/CMakeLists.txt": b""},
        )
        result = run_tool("check", "--dry-run", "--root", self.tmp)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        build_lines = [
            line for line in result.stdout.splitlines() if "cmake --build" in line
        ]
        self.assertEqual(len(build_lines), 2, result.stdout)
        for line in build_lines:
            self.assertRegex(line, r" --parallel [1-9][0-9]*$")
        self.assertEqual(gsp.build_jobs(), str(os.cpu_count() or 1))


class InterruptedCallTests(TempDirTest):
    """The message for a native call that stopped a test process."""

    IN_PROGRESS = (
        json.dumps(
            {
                "event": "start",
                "id": "call-1",
                "test": "Replay",
                "function": "a.b",
                "case": "a.b/one.gspb",
                "pass": "second call",
                "thread": 0,
            }
        )
        + "\n"
    ).encode()
    FINISHED = (
        json.dumps(
            {
                "event": "start",
                "id": "call-1",
                "test": "Replay",
                "function": "a.b",
                "case": "a.b/one.gspb",
                "pass": "second call",
                "thread": 0,
            }
        )
        + "\n"
        + json.dumps({"event": "end", "id": "call-1"})
        + "\n"
    ).encode()
    TRACE = "bin/Debug/net8.0/gsp-last-call-Replay.txt"

    def test_a_call_in_progress_is_reported_with_its_file(self) -> None:
        write_files(self.tmp, {self.TRACE: self.IN_PROGRESS})
        messages = gsp.interrupted_calls(self.tmp, time.time() - 60)
        self.assertEqual(len(messages), 1)
        self.assertIn("A native call stopped the test process", messages[0])
        self.assertIn("test Replay, function a.b, case a.b/one.gspb", messages[0])
        self.assertIn("pass second call, thread 0", messages[0])
        self.assertIn(str(self.tmp / self.TRACE), messages[0])

    def test_each_unmatched_start_is_reported(self) -> None:
        first = json.loads(self.IN_PROGRESS)
        second = {**first, "id": "call-2", "function": "a.c", "thread": 1}
        ended = {**first, "id": "call-3", "function": "a.d"}
        trace = "\n".join(
            json.dumps(event)
            for event in (
                first,
                second,
                ended,
                {"event": "end", "id": "call-3"},
            )
        )
        write_files(self.tmp, {self.TRACE: (trace + "\n").encode()})

        messages = gsp.interrupted_calls(self.tmp, time.time() - 60)

        self.assertEqual(len(messages), 2)
        self.assertIn("function a.b", messages[0])
        self.assertIn("function a.c", messages[1])

    def test_a_finished_check_is_not_reported(self) -> None:
        write_files(self.tmp, {self.TRACE: self.FINISHED})
        self.assertEqual(gsp.interrupted_calls(self.tmp, time.time() - 60), [])

    def test_a_file_from_an_earlier_run_is_not_reported(self) -> None:
        write_files(self.tmp, {self.TRACE: self.IN_PROGRESS})
        old = time.time() - 3600
        os.utime(self.tmp / self.TRACE, (old, old))
        self.assertEqual(gsp.interrupted_calls(self.tmp, time.time() - 60), [])

    def test_a_project_without_output_has_no_message(self) -> None:
        self.assertEqual(gsp.interrupted_calls(self.tmp, 0.0), [])


if __name__ == "__main__":
    unittest.main()
