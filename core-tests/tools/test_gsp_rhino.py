"""Tests for core/tools/gsp_rhino.py.

The tests do not start Rhino. A small Python file takes the place of rhinocode: it lists
the Rhino processes that a test gives, and it runs the launcher with Python.
"""

from __future__ import annotations

import subprocess
import sys
import time
import unittest
from pathlib import Path

from gsp_test_support import REPO, TempDirTest, write_files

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


if __name__ == "__main__":
    unittest.main()
