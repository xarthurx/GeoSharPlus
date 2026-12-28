"""Tests for core/tools/gsp_rhino.py.

The tests do not start Rhino. A small Python file takes the place of rhinocode: it lists
the Rhino processes that a test gives, and it runs the launcher with Python.
"""

from __future__ import annotations

import subprocess
import sys
import time
import unittest
from contextlib import ExitStack, redirect_stdout
from io import StringIO
from pathlib import Path
from unittest.mock import patch

from gsp_test_support import REPO, TempDirTest, write_files

sys.path.insert(0, str(REPO / "core" / "tools"))
import gsp_rhino
import rhino_runner

TOOL = REPO / "core" / "tools" / "gsp_rhino.py"

# The fake rhinocode. The file "instances.txt" beside it has one line for each call of
# "list": the Rhino processes of that call, with a comma between them. The last line
# stays for all later calls. The file "calls.txt" gets the arguments of each call.
FAKE_RHINOCODE = b"""import pathlib
import runpy
import sys

here = pathlib.Path(__file__).parent
arguments = sys.argv[1:]
with open(here / "calls.txt", "a") as stream:
    stream.write(" ".join(arguments) + "\\n")
if arguments == ["list"]:
    lines = (here / "instances.txt").read_text().splitlines()
    counter = here / "list-count.txt"
    count = int(counter.read_text()) if counter.exists() else 0
    counter.write_text(str(count + 1))
    line = lines[min(count, len(lines) - 1)] if lines else ""
    print("       PID ID                             DOC                  PATH")
    for item in [word for word in line.split(",") if word]:
        print("     %s rhinocode_remotepipe_%s" % (item, item))
elif "script" in arguments and (here / "run-scripts.txt").exists():
    runpy.run_path(arguments[-1], run_name="__main__")
"""

PASSING_SCRIPT = b"""import os
folder = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "artifacts", "rhino-test")
with open(os.path.join(folder, "report.txt"), "w") as stream:
    stream.write("ok    the first test\\nRESULT: PASS (1 tests, 0 failed)\\n")
"""

FAILING_SCRIPT = PASSING_SCRIPT.replace(
    b"ok    the first test\\nRESULT: PASS (1 tests, 0 failed)",
    b"FAIL  the first test: the area is 5\\nRESULT: FAIL (1 tests, 1 failed)",
)


class RhinoRunnerTests(TempDirTest):
    def setUp(self) -> None:
        super().setUp()
        self.fake = self.tmp / "fake" / "rhinocode.py"
        write_files(
            self.tmp, {"fake/rhinocode.py": FAKE_RHINOCODE, "fake/run-scripts.txt": b""}
        )
        self.set_instances("4242")

    def set_instances(self, *lines: str) -> None:
        (self.tmp / "fake" / "instances.txt").write_text("\n".join(lines) + "\n")

    def set_script(self, content: bytes) -> None:
        write_files(self.tmp, {"tests/rhino_smoke.py": content})

    def test_launcher_keeps_report_after_successful_system_exit(self) -> None:
        folder = self.tmp / "launcher-success"
        folder.mkdir()
        report = folder / "report.txt"
        script = folder / "script.py"
        script.write_text(
            f"from pathlib import Path\n"
            f"Path({str(report)!r}).write_text('RESULT: PASS (1 tests, 0 failed)\\n')\n"
            "raise SystemExit(0)\n",
            encoding="utf-8",
        )
        launcher = folder / "launcher.py"
        rhino_runner._write_launcher(launcher, script, report, [])
        result = subprocess.run([sys.executable, str(launcher)], capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(report.read_text(encoding="utf-8"), "RESULT: PASS (1 tests, 0 failed)\n")

    def test_launcher_preserves_report_after_nonzero_system_exit(self) -> None:
        folder = self.tmp / "launcher-failure"
        folder.mkdir()
        report = folder / "report.txt"
        script = folder / "script.py"
        complete_report = "FAIL  sample: expected failure\nRESULT: FAIL (1 tests, 1 failed)\n"
        script.write_text(
            f"from pathlib import Path\n"
            f"Path({str(report)!r}).write_text({complete_report!r})\n"
            "raise SystemExit(1)\n",
            encoding="utf-8",
        )
        launcher = folder / "launcher.py"
        rhino_runner._write_launcher(launcher, script, report, [])
        result = subprocess.run([sys.executable, str(launcher)], capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(report.read_text(encoding="utf-8"), complete_report)

    def test_launcher_reports_nonzero_system_exit_when_no_report_exists(self) -> None:
        folder = self.tmp / "launcher-no-report"
        folder.mkdir()
        report = folder / "report.txt"
        script = folder / "script.py"
        script.write_text("raise SystemExit(7)\n", encoding="utf-8")
        launcher = folder / "launcher.py"
        rhino_runner._write_launcher(launcher, script, report, [])
        result = subprocess.run([sys.executable, str(launcher)], capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("SystemExit: 7", report.read_text(encoding="utf-8"))
        self.assertIn("RESULT: FAIL", report.read_text(encoding="utf-8"))

    def run_runner(self, *arguments: object) -> subprocess.CompletedProcess[str]:
        command = [
            sys.executable,
            str(TOOL),
            "--root",
            str(self.tmp),
            "--rhinocode",
            str(self.fake),
        ]
        command += [str(argument) for argument in arguments]
        result = subprocess.run(command, capture_output=True, text=True, check=False)
        # A report can have the traceback of a test script. The tool must not raise.
        self.assertNotIn("Traceback", result.stderr)
        return result

    def calls(self) -> list[str]:
        return (self.tmp / "fake" / "calls.txt").read_text().splitlines()

    def test_a_passing_report_gives_exit_code_0(self) -> None:
        self.set_script(PASSING_SCRIPT)
        result = self.run_runner()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("Rhino process 4242 runs", result.stdout)
        self.assertIn("ok    the first test", result.stdout)
        self.assertTrue(
            result.stdout.rstrip().endswith("RESULT: PASS (1 tests, 0 failed)")
        )
        launcher = self.tmp / "artifacts" / "rhino-test" / "launcher.py"
        self.assertIn(
            f"-r rhinocode_remotepipe_4242 script {launcher.resolve()}", self.calls()
        )

    def test_a_failing_report_gives_exit_code_1(self) -> None:
        self.set_script(FAILING_SCRIPT)
        result = self.run_runner()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("FAIL  the first test: the area is 5", result.stdout)

    def test_an_old_report_is_not_the_result(self) -> None:
        # The script writes no report. A passing report from an earlier run must not count.
        self.set_script(b"")
        write_files(
            self.tmp,
            {"artifacts/rhino-test/report.txt": b"RESULT: PASS (1 tests, 0 failed)\n"},
        )
        result = self.run_runner()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("The script ended and wrote no report.", result.stdout)
        self.assertIn("RESULT: FAIL", result.stdout)

    def test_a_script_that_raises_gives_a_failing_report_with_the_reason(self) -> None:
        self.set_script(b"raise RuntimeError('the harness is broken')\n")
        result = self.run_runner()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("The test script did not finish:", result.stdout)
        self.assertIn("RuntimeError: the harness is broken", result.stdout)

    def test_no_rhino_is_a_usage_error(self) -> None:
        self.set_script(PASSING_SCRIPT)
        self.set_instances("")
        result = self.run_runner()
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("No Rhino accepts scripts", result.stderr)
        self.assertEqual(self.calls(), ["list"])

    def test_two_rhinos_need_a_selection(self) -> None:
        self.set_script(PASSING_SCRIPT)
        self.set_instances("11,22")
        result = self.run_runner()
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("rhinocode_remotepipe_11, rhinocode_remotepipe_22", result.stderr)

        result = self.run_runner("--instance", "rhinocode_remotepipe_22")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("Rhino process 22 runs", result.stdout)

    def test_no_report_in_time_is_a_failure(self) -> None:
        self.set_script(PASSING_SCRIPT)
        (self.tmp / "fake" / "run-scripts.txt").unlink()
        result = self.run_runner("--timeout", "0.5")
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("FAILED: Rhino gave no report in 0.5 seconds.", result.stdout)

    def test_a_rhino_that_stops_is_a_failure_with_the_test_in_progress(self) -> None:
        self.set_script(PASSING_SCRIPT)
        (self.tmp / "fake" / "run-scripts.txt").unlink()
        # The first "list" finds the process. The later calls do not.
        self.set_instances("4242", "")
        progress = self.tmp / "artifacts" / "rhino-test" / "progress.txt"

        # The tool deletes an old progress file. Write the file after the tool starts.
        command = [
            sys.executable,
            str(TOOL),
            "--root",
            str(self.tmp),
            "--rhinocode",
            str(self.fake),
        ]
        process = subprocess.Popen(
            [*command, "--timeout", "60"],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        self.addCleanup(process.kill)
        launcher = self.tmp / "artifacts" / "rhino-test" / "launcher.py"
        for _ in range(200):
            if launcher.exists():
                break
            self.assertIsNone(
                process.poll(), "the tool ended before it wrote the launcher"
            )
            time.sleep(0.05)
        progress.write_text("in progress: Mesh Centroid: a unit cube\n")
        stdout, stderr = process.communicate(timeout=60)
        self.assertEqual(process.returncode, 1, stdout + stderr)
        self.assertIn("FAILED: Rhino process 4242 stopped during the test.", stdout)
        self.assertIn("in progress: Mesh Centroid: a unit cube", stdout)

    def test_a_missing_test_script_is_a_usage_error(self) -> None:
        result = self.run_runner()
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("rhino_smoke.py was not found", result.stderr)

    def test_a_missing_rhinocode_is_a_usage_error(self) -> None:
        self.set_script(PASSING_SCRIPT)
        command = [sys.executable, str(TOOL), "--root", str(self.tmp)]
        missing = Path(self.tmp / "no-such-rhinocode")
        result = subprocess.run(
            [*command, "--rhinocode", str(missing)],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("rhinocode was not found", result.stderr)


class StartRhinoTests(TempDirTest):
    def setUp(self) -> None:
        super().setUp()
        self.script = self.tmp / "script.py"
        self.script.write_text("pass\n")
        self.code = self.tmp / "rhinocode"

    def test_start_does_not_start_when_a_rhino_is_open(self) -> None:
        with ExitStack() as stack:
            stack.enter_context(patch.object(rhino_runner, "find_rhinocode", return_value=self.code))
            stack.enter_context(patch.object(rhino_runner, "remove_stale_pipe_files"))
            stack.enter_context(patch.object(rhino_runner, "rhino_process_ids", return_value=[45]))
            start = stack.enter_context(patch.object(rhino_runner, "start_rhino_process"))
            with self.assertRaises(rhino_runner.RhinoBusyError):
                rhino_runner.run_script(
                    self.tmp,
                    self.script,
                    rhinocode=str(self.code),
                    start_rhino=True,
                )
        start.assert_not_called()

    def _start_mocks(self, process: int, close_result: bool = True):
        calls: list[list[str]] = []
        folder = self.tmp / "artifacts" / "rhino-test"

        def run_code(_code: Path, arguments: list[str], timeout: float = 120.0) -> str:
            calls.append(arguments)
            if "script" in arguments and arguments[-1].endswith("launcher.py"):
                folder.mkdir(parents=True, exist_ok=True)
                (folder / "report.txt").write_text("ok    sample\nRESULT: PASS (1 tests, 0 failed)\n")
            return ""

        process_ids = [[], [process], [process]]
        if close_result:
            process_ids.append([])
        return (
            patch.object(rhino_runner, "find_rhinocode", return_value=self.code),
            patch.object(rhino_runner, "remove_stale_pipe_files"),
            patch.object(rhino_runner, "rhino_process_ids", side_effect=process_ids),
            patch.object(rhino_runner, "start_rhino_process", return_value=process),
            patch.object(rhino_runner, "instances", return_value=[(process, f"rhinocode_remotepipe_{process}")]),
            patch.object(rhino_runner, "run_rhinocode", side_effect=run_code),
            patch.object(rhino_runner, "close_rhino_process"),
            calls,
        )

    def test_tool_closes_only_the_process_it_started(self) -> None:
        patches = self._start_mocks(4242)
        with ExitStack() as stack:
            close = stack.enter_context(patches[6])
            for patcher in patches[:6]:
                stack.enter_context(patcher)
            result = rhino_runner.run_script(
                self.tmp,
                self.script,
                rhinocode=str(self.code),
                start_rhino=True,
            )
        self.assertEqual(result, 0)
        close.assert_called_once_with(self.code, "rhinocode_remotepipe_4242", 4242, self.tmp / "artifacts" / "rhino-test")

    def test_tool_reports_a_rhino_that_does_not_exit(self) -> None:
        calls = []
        folder = self.tmp / "artifacts" / "rhino-test"

        def run_code(_code: Path, arguments: list[str], timeout: float = 120.0) -> str:
            calls.append(arguments)
            if "script" in arguments and arguments[-1].endswith("launcher.py"):
                folder.mkdir(parents=True, exist_ok=True)
                (folder / "report.txt").write_text("RESULT: PASS (1 tests, 0 failed)\n")
            return ""

        process_ids = [[], [4343], [4343]]
        output = StringIO()
        with ExitStack() as stack:
            stack.enter_context(patch.object(rhino_runner, "find_rhinocode", return_value=self.code))
            stack.enter_context(patch.object(rhino_runner, "remove_stale_pipe_files"))
            stack.enter_context(patch.object(rhino_runner, "rhino_process_ids", side_effect=process_ids))
            stack.enter_context(patch.object(rhino_runner, "start_rhino_process", return_value=4343))
            stack.enter_context(patch.object(rhino_runner, "instances", return_value=[(4343, "rhino-id")]))
            stack.enter_context(patch.object(rhino_runner, "run_rhinocode", side_effect=run_code))
            stack.enter_context(patch.object(rhino_runner, "close_rhino_process"))
            stack.enter_context(patch.object(rhino_runner, "_wait_for_close", return_value=False))
            stack.enter_context(redirect_stdout(output))
            result = rhino_runner.run_script(
                self.tmp,
                self.script,
                rhinocode=str(self.code),
                start_rhino=True,
            )
        self.assertEqual(result, 1)
        self.assertIn("Rhino process 4343 did not exit within 30 seconds", output.getvalue())

    def test_start_does_not_use_or_close_a_different_process(self) -> None:
        clock = [0.0]
        queries = [0]

        def process_ids(_code: Path, timeout: float = 10.0):
            queries[0] += 1
            if queries[0] == 1:
                return []
            clock[0] = 150.0
            return [4343]

        output = StringIO()
        with ExitStack() as stack:
            stack.enter_context(patch.object(rhino_runner, "find_rhinocode", return_value=self.code))
            stack.enter_context(patch.object(rhino_runner, "remove_stale_pipe_files"))
            stack.enter_context(patch.object(rhino_runner, "rhino_process_ids", side_effect=process_ids))
            stack.enter_context(patch.object(rhino_runner, "start_rhino_process", return_value=4242))
            stack.enter_context(
                patch.object(rhino_runner, "instances", return_value=[(4343, "foreign-rhino")])
            )
            close = stack.enter_context(patch.object(rhino_runner, "close_rhino_process"))
            stack.enter_context(patch.object(rhino_runner.time, "monotonic", side_effect=lambda: clock[0]))
            stack.enter_context(redirect_stdout(output))
            result = rhino_runner.run_script(
                self.tmp,
                self.script,
                rhinocode=str(self.code),
                start_rhino=True,
            )
        self.assertEqual(result, 1)
        self.assertIn("process 4242 did not start its script server", output.getvalue())
        close.assert_not_called()

    def test_start_reports_its_process_when_the_script_server_does_not_start(self) -> None:
        clock = [0.0]
        queries = [0]

        def process_ids(_code: Path, timeout: float = 10.0):
            queries[0] += 1
            if queries[0] == 1:
                return []
            clock[0] = timeout
            return [4242]

        output = StringIO()
        with ExitStack() as stack:
            stack.enter_context(patch.object(rhino_runner, "find_rhinocode", return_value=self.code))
            stack.enter_context(patch.object(rhino_runner, "remove_stale_pipe_files"))
            stack.enter_context(patch.object(rhino_runner, "rhino_process_ids", side_effect=process_ids))
            stack.enter_context(patch.object(rhino_runner, "start_rhino_process", return_value=4242))
            stack.enter_context(patch.object(rhino_runner, "instances", return_value=[]))
            close = stack.enter_context(patch.object(rhino_runner, "close_rhino_process"))
            stack.enter_context(patch.object(rhino_runner.time, "monotonic", side_effect=lambda: clock[0]))
            stack.enter_context(redirect_stdout(output))
            result = rhino_runner.run_script(
                self.tmp,
                self.script,
                rhinocode=str(self.code),
                start_rhino=True,
            )
        self.assertEqual(result, 1)
        self.assertIn("Rhino process 4242 did not start its script server", output.getvalue())
        self.assertIn("Rhino process 4242 remains open", output.getvalue())
        close.assert_not_called()

    def test_stale_pipe_removal_keeps_a_live_process_pipe(self) -> None:
        folder = self.tmp / "tmp"
        folder.mkdir()
        stale = folder / "CoreFxPipe_rhinocode_remotepipe_111"
        live = folder / "CoreFxPipe_rhinocode_remotepipe_222"
        stale.touch()
        live.touch()
        with ExitStack() as stack:
            stack.enter_context(patch.object(rhino_runner.sys, "platform", "darwin"))
            stack.enter_context(patch.dict(rhino_runner.os.environ, {"TMPDIR": str(folder)}))
            stack.enter_context(
                patch.object(rhino_runner, "_pid_exists", side_effect=lambda pid: pid == 222)
            )
            rhino_runner.remove_stale_pipe_files()
        self.assertFalse(stale.exists())
        self.assertTrue(live.exists())

    def test_start_wait_bounds_each_list_poll_by_the_remaining_time(self) -> None:
        clock = [0.0]
        seen = []

        def list_instances(_code: Path, timeout: float = 120.0):
            seen.append(timeout)
            clock[0] += timeout
            return []

        with ExitStack() as stack:
            stack.enter_context(patch.object(rhino_runner.time, "monotonic", side_effect=lambda: clock[0]))
            stack.enter_context(patch.object(rhino_runner, "instances", side_effect=list_instances))
            with self.assertRaisesRegex(rhino_runner.ToolError, "did not start"):
                rhino_runner._wait_for_new_instance(self.code, timeout=12.0)
        self.assertEqual(seen, [12.0])

    def test_close_wait_bounds_process_polls_and_does_not_poll_after_deadline(self) -> None:
        clock = [0.0]
        seen = []

        def process_ids(_code: Path, timeout: float = 10.0):
            seen.append(timeout)
            clock[0] += timeout
            return [88]

        with ExitStack() as stack:
            stack.enter_context(patch.object(rhino_runner.time, "monotonic", side_effect=lambda: clock[0]))
            stack.enter_context(patch.object(rhino_runner, "rhino_process_ids", side_effect=process_ids))
            self.assertFalse(rhino_runner._wait_for_close(self.code, 88, timeout=20.0))
        self.assertEqual(seen, [20.0])

    def test_cli_returns_three_when_rhino_is_busy(self) -> None:
        with patch.object(gsp_rhino, "run", side_effect=rhino_runner.RhinoBusyError("busy")):
            self.assertEqual(gsp_rhino.main(["--start-rhino"]), 3)


if __name__ == "__main__":
    unittest.main()
