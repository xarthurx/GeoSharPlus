"""Tests for the install-test command and its Rhino-side pure functions."""

from __future__ import annotations

import json
import subprocess
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from gsp_test_support import REPO, TempDirTest

sys.path.insert(0, str(REPO / "core" / "tools"))
import gsp_install_test as install
import rhino_install_test as inside
from rhino_runner import RhinoBusyError

TOOL = REPO / "core" / "tools" / "gsp_install_test.py"
PLUGIN_ID = "9adf88b1-427d-4ce4-b72b-288d09821271"
COMPONENT_ID = "80bb92aa-6cc4-4cd0-bfa8-a841ecbb9da8"
INSTANCE_ID = "ce651791-b3ed-4089-b541-42f69eb43303"
FAKE_INSTALL_RHINOCODE = b"""import ast
import json
import pathlib
import sys

here = pathlib.Path(__file__).parent
arguments = sys.argv[1:]
if arguments == ["list"]:
    print("4242 rhinocode_remotepipe_4242")
elif "script" in arguments:
    launcher = pathlib.Path(arguments[-1])
    values = {}
    for item in ast.parse(launcher.read_text(encoding="utf-8")).body:
        if isinstance(item, ast.Assign) and len(item.targets) == 1:
            target = item.targets[0]
            if isinstance(target, ast.Name) and target.id in ("ARGS", "REPORT", "SCRIPT"):
                values[target.id] = ast.literal_eval(item.value)
    settings_path = pathlib.Path(values["ARGS"][0])
    capture = {
        "args": values["ARGS"],
        "report": values["REPORT"],
        "script": values["SCRIPT"],
        "settings": json.loads(settings_path.read_text(encoding="utf-8")),
    }
    (here / "capture.json").write_text(json.dumps(capture), encoding="utf-8")
    pathlib.Path(values["REPORT"]).write_text(
        "ok    fake Rhino report\\nRESULT: PASS (1 tests, 0 failed)\\n",
        encoding="utf-8",
    )
"""


def config(files=None):
    value = {"plugin": {"name": "igMesh", "id": PLUGIN_ID}}
    if files is not None:
        value["files"] = files
    return value


def parameter(parameter_type="GH_MeshParam", access="item", optional=False):
    return {
        "type": parameter_type,
        "access": access,
        "optional": optional,
        "name": "Mesh",
        "nickname": "M",
    }


def record(component_id=COMPONENT_ID, parameter_value=None, instance=INSTANCE_ID):
    if parameter_value is None:
        parameter_value = parameter()
    return {
        "plugins": {
            "igMesh": {
                "id": PLUGIN_ID,
                "version": "0.6.5",
                "components": [
                    {
                        "guid": component_id,
                        "class": "igMesh.MeshInfo",
                        "name": "Mesh Info",
                        "inputs": [parameter_value],
                        "outputs": [parameter("GH_NumberParam", "item")],
                    }
                ],
            }
        },
        "documents": {
            "sample.gh": {
                "saved_objects": 1,
                "loaded_objects": 1,
                "missing": [],
                "solve_seconds": 0.1,
                "objects": [
                    {
                        "instance": instance,
                        "guid": component_id,
                        "name": "Mesh Info",
                        "nickname": "igMeshInfo",
                        "library_id": PLUGIN_ID,
                        "kind": "component",
                        "level": "Blank",
                        "errors": [],
                        "warnings": [],
                        "remarks": [],
                        "message": "",
                        "inputs": [
                            {
                                "name": "Mesh",
                                "nickname": "M",
                                "sources": 1,
                                "recipients": 0,
                                "counts": [1],
                                "summary": {
                                    "count": 1,
                                    "kinds": {"Mesh": 1},
                                    "numbers": 2,
                                    "nonfinite": 0,
                                    "sum": 10.0,
                                    "abs": 10.0,
                                    "min": 4.0,
                                    "max": 6.0,
                                },
                            }
                        ],
                        "outputs": [],
                    }
                ],
            }
        },
    }


class ConfigTests(TempDirTest):
    def setUp(self) -> None:
        super().setUp()
        self.compat = self.tmp / "tests" / "compat"
        self.compat.mkdir(parents=True)

    def write_config(self, value) -> None:
        path = self.compat / "install-test.json"
        if isinstance(value, bytes):
            path.write_bytes(value)
        else:
            path.write_text(json.dumps(value), encoding="utf-8")

    def test_missing_files_uses_sorted_gh_files_and_defaults(self) -> None:
        self.write_config(config())
        (self.compat / "z.gh").touch()
        (self.compat / "a.gh").touch()
        (self.compat / "ignore.txt").touch()
        result = install.load_config(self.tmp)
        self.assertEqual([item["file"] for item in result["files"]], ["a.gh", "z.gh"])
        self.assertEqual(
            [(item["editor"], item["allow_errors"]) for item in result["files"]],
            [(True, False), (True, False)],
        )

    def test_explicit_file_defaults_and_values(self) -> None:
        (self.compat / "old.gh").touch()
        self.write_config(config([{"file": "old.gh", "editor": False, "allow_errors": True}]))
        result = install.load_config(self.tmp)
        self.assertEqual(result["files"][0]["editor"], False)
        self.assertEqual(result["files"][0]["allow_errors"], True)
        self.assertEqual(Path(result["files"][0]["path"]), self.compat / "old.gh")

    def test_invalid_configuration_cases_give_clear_errors(self) -> None:
        (self.compat / "valid.gh").touch()
        cases = [
            (b"{ bad json", "cannot read install-test configuration"),
            ({"plugin": {"name": "igMesh", "id": PLUGIN_ID}, "extra": 1}, "unknown key 'extra'"),
            ({"plugin": "igMesh"}, "plugin must be an object"),
            ({"plugin": {"name": "igMesh", "id": PLUGIN_ID, "extra": 1}}, "unknown key 'extra' in plugin"),
            ({"plugin": {"name": 4, "id": PLUGIN_ID}}, "plugin.name must be a non-empty string"),
            ({"plugin": {"name": "igMesh", "id": 4}}, "plugin.id must be a non-empty string"),
            ({"plugin": {"name": "igMesh", "id": "bad"}}, "plugin.id must be a UUID"),
            (config(None) | {"files": None}, "files must be a list"),
            (config(["valid.gh"]), "files[0] must be an object"),
            (config([{"file": "valid.gh", "extra": True}]), "unknown key 'extra' in files[0]"),
            (config([{"file": "missing.gh"}]), "compatibility file was not found"),
            (config([{"file": "valid.gh", "editor": 1}]), "files[0].editor must be a boolean"),
            (
                config([{"file": "valid.gh", "allow_errors": 1}]),
                "files[0].allow_errors must be a boolean",
            ),
            (
                config([{"file": str(self.compat / "valid.gh")}]),
                "files[0].file must be relative to tests/compat",
            ),
        ]
        for value, expected in cases:
            with self.subTest(expected=expected):
                self.write_config(value)
                with self.assertRaises(install.ToolError) as caught:
                    install.load_config(self.tmp)
                self.assertIn(expected, str(caught.exception))

    def test_missing_config_gives_a_clear_error(self) -> None:
        with self.assertRaisesRegex(install.ToolError, "install-test configuration was not found"):
            install.load_config(self.tmp)


class SettingsTests(TempDirTest):
    def setUp(self) -> None:
        super().setUp()
        self.compat = self.tmp / "tests" / "compat"
        self.compat.mkdir(parents=True)
        (self.compat / "install-test.json").write_text(json.dumps(config()), encoding="utf-8")

    def test_run_settings_file_has_resolved_plugin_files_and_version(self) -> None:
        (self.compat / "old.gh").touch()
        parsed = install.load_config(self.tmp)
        args = SimpleNamespace(command="run", version="0.6.5", record="before", recipe=None, file=None)
        settings = install.make_settings(self.tmp, "run", parsed, args)
        path = install.write_settings(self.tmp / "artifacts" / "install-test", settings)
        self.addCleanup(path.unlink, missing_ok=True)
        self.assertEqual(path.parent, self.tmp / "artifacts" / "install-test")
        self.assertEqual(json.loads(path.read_text(encoding="utf-8")), settings)
        self.assertEqual(settings["files"][0]["path"], str((self.compat / "old.gh").resolve()))
        self.assertEqual(settings["version"], "0.6.5")

    def test_save_settings_validate_recipe_and_target(self) -> None:
        (self.compat / "recipes.py").write_text("def sample(builder):\n    pass\n", encoding="utf-8")
        (self.compat / "existing.gh").touch()
        parsed = install.load_config(self.tmp)
        args = SimpleNamespace(command="save", version=None, record=None, recipe="sample", file="next.gh")
        settings = install.make_settings(self.tmp, "save", parsed, args)
        self.assertEqual(settings["path"], str((self.compat / "next.gh").resolve()))
        self.assertEqual(settings["recipe"], "sample")
        self.assertTrue(install.recipe_exists(self.compat, "all-components"))
        self.assertTrue(install.recipe_exists(self.compat, "sample"))
        self.assertFalse(install.recipe_exists(self.compat, "missing"))
        with self.assertRaisesRegex(install.ToolError, "refusing to replace"):
            install.validate_save(self.tmp, "sample", "existing.gh")

    def test_record_name_rejects_path_parts_and_adds_json_extension(self) -> None:
        folder = self.tmp / "records"
        self.assertEqual(install.record_path(folder, "before"), folder / "before.json")
        self.assertEqual(install.record_path(folder, "after.json"), folder / "after.json")
        for name in ("", "../escape", "sub/record"):
            with self.subTest(name=name), self.assertRaises(install.ToolError):
                install.record_path(folder, name)

    def test_busy_rhino_returns_exit_code_three_for_install_test(self) -> None:
        (self.compat / "sample.gh").touch()
        fake_code = self.tmp / "rhinocode"
        args = [
            "--root",
            str(self.tmp),
            "run",
            "--rhinocode",
            str(fake_code),
            "--start-rhino",
        ]
        with patch.object(install, "run_script", side_effect=RhinoBusyError("busy")):
            self.assertEqual(install.main(args), 3)

    def test_settings_reject_unknown_keys_and_wrong_types(self) -> None:
        path = self.tmp / "settings.json"
        base = {
            "mode": "run",
            "root": str(self.tmp),
            "plugin": {"name": "igMesh", "id": PLUGIN_ID},
            "version": None,
            "record": None,
            "files": [],
        }
        cases = [
            ({**base, "other": 1}, "unknown key 'other'"),
            ({**base, "mode": 3}, "mode must be 'run' or 'save'"),
            ({**base, "root": 2}, "root must be a non-empty string"),
            ({**base, "plugin": {"name": "igMesh", "id": PLUGIN_ID, "x": 1}}, "unknown key 'x'"),
            ({**base, "version": 2}, "version must be a non-empty string"),
            ({**base, "record": "../bad"}, "record must be one file name"),
            ({**base, "files": None}, "files must be a list"),
            ({**base, "files": ["old.gh"]}, "files[0] must be an object"),
            ({**base, "files": [{"file": "x.gh", "path": "/x", "editor": 1, "allow_errors": False}]}, "editor must be a boolean"),
            ({**base, "files": [{"file": "x.gh", "path": "/x", "editor": True, "allow_errors": 1}]}, "allow_errors must be a boolean"),
        ]
        for value, expected in cases:
            with self.subTest(expected=expected):
                path.write_text(json.dumps(value), encoding="utf-8")
                with self.assertRaises(inside.SettingsError) as caught:
                    inside.load_settings(path)
                self.assertIn(expected, str(caught.exception))


class CliLaunchTests(TempDirTest):
    def setUp(self) -> None:
        super().setUp()
        self.compat = self.tmp / "tests" / "compat"
        self.compat.mkdir(parents=True)
        self.fake = self.tmp / "rhinocode.py"
        self.fake.write_bytes(FAKE_INSTALL_RHINOCODE)
        config_path = self.compat / "install-test.json"
        config_path.write_text(json.dumps(config()), encoding="utf-8")

    def run_cli(self, *arguments: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(TOOL), "--root", str(self.tmp), *arguments],
            capture_output=True,
            text=True,
            check=False,
        )

    def assert_launch_settings(self, mode: str) -> dict:
        capture = json.loads((self.tmp / "capture.json").read_text(encoding="utf-8"))
        self.assertEqual(len(capture["args"]), 1)
        settings_path = Path(capture["args"][0])
        self.assertEqual(capture["settings"]["mode"], mode)
        self.assertFalse(settings_path.exists())
        report_path = Path(capture["report"])
        self.assertEqual(
            report_path.read_text(encoding="utf-8"),
            "ok    fake Rhino report\nRESULT: PASS (1 tests, 0 failed)\n",
        )
        return capture["settings"]

    def test_run_cli_passes_settings_to_launcher_and_cleans_up(self) -> None:
        (self.compat / "old.gh").touch()
        (self.compat / "install-test.json").write_text(
            json.dumps(config([{"file": "old.gh", "editor": False}])), encoding="utf-8"
        )
        result = self.run_cli(
            "run",
            "--version",
            "0.6.5",
            "--record",
            "before",
            "--rhinocode",
            str(self.fake),
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("RESULT: PASS (1 tests, 0 failed)", result.stdout)
        settings = self.assert_launch_settings("run")
        self.assertEqual(settings["plugin"]["id"], PLUGIN_ID)
        self.assertEqual(settings["version"], "0.6.5")
        self.assertEqual(settings["record"], "before")
        self.assertEqual(settings["files"][0]["file"], "old.gh")
        self.assertFalse(settings["files"][0]["editor"])

    def test_save_cli_passes_settings_to_launcher_and_cleans_up(self) -> None:
        result = self.run_cli(
            "save",
            "--recipe",
            "all-components",
            "--file",
            "sample.gh",
            "--rhinocode",
            str(self.fake),
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("RESULT: PASS (1 tests, 0 failed)", result.stdout)
        settings = self.assert_launch_settings("save")
        self.assertEqual(settings["plugin"]["id"], PLUGIN_ID)
        self.assertEqual(settings["recipe"], "all-components")
        self.assertEqual(settings["file"], "sample.gh")
        self.assertEqual(settings["path"], str((self.compat / "sample.gh").resolve()))


class CompareTests(TempDirTest):
    def write_record(self, name: str, value) -> Path:
        path = self.tmp / name
        path.write_text(json.dumps(value), encoding="utf-8")
        return path

    def run_compare(self, old: Path, new: Path, verbose: bool = False) -> subprocess.CompletedProcess[str]:
        command = [sys.executable, str(TOOL), "compare", str(old), str(new)]
        if verbose:
            command.append("--verbose")
        result = subprocess.run(
            command,
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertNotIn("Traceback", result.stderr)
        return result

    def test_compare_returns_zero_for_same_record_and_value_differences(self) -> None:
        old = record()
        new = record()
        old_path = self.write_record("old.json", old)
        self.assertEqual(self.run_compare(old_path, self.write_record("new.json", new)).returncode, 0)
        new["documents"]["sample.gh"]["objects"][0]["inputs"][0]["summary"]["sum"] = 11.0
        result = self.run_compare(old_path, self.write_record("new.json", new))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("DIFFERENT", result.stdout)

    def test_compare_returns_one_for_missing_component_changed_signature_or_object(self) -> None:
        old_path = self.write_record("old.json", record())
        changed_component = record(component_id="new-guid")
        result = self.run_compare(old_path, self.write_record("missing-component.json", changed_component))
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)

        changed_parameter = record(parameter_value=parameter("GH_PointParam"))
        result = self.run_compare(old_path, self.write_record("changed-signature.json", changed_parameter))
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)

        changed_object = record(instance="new-instance")
        result = self.run_compare(old_path, self.write_record("missing-object.json", changed_object))
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)

    def test_compare_pairs_parameters_by_side_and_index_and_prints_all_value_changes(self) -> None:
        old = record()
        new = record()
        new_item = new["documents"]["sample.gh"]["objects"][0]
        new_item["inputs"][0]["nickname"] = "renamed"
        new_item["inputs"][0]["summary"]["sum"] = 10.000001
        old_path = self.write_record("old.json", old)
        result = self.run_compare(old_path, self.write_record("renamed.json", new))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("SINGLE PRECISION", result.stdout)
        self.assertIn("input 0 [M] -> [renamed]", result.stdout)
        self.assertNotIn("PARAMETERS", result.stdout)

        new_item["inputs"][0]["summary"]["sum"] = 10.0 + 1e-14
        result = self.run_compare(old_path, self.write_record("same-values.json", new))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("SAME VALUES", result.stdout)

    def test_compare_verbose_prints_matching_parameter_summaries(self) -> None:
        old_path = self.write_record("old.json", record())
        new_path = self.write_record("new.json", record())
        normal = self.run_compare(old_path, new_path)
        verbose = self.run_compare(old_path, new_path, verbose=True)
        self.assertEqual(normal.returncode, 0, normal.stdout + normal.stderr)
        self.assertEqual(verbose.returncode, 0, verbose.stdout + verbose.stderr)
        self.assertNotIn("  SAME ", normal.stdout)
        self.assertIn("  SAME Mesh Info [igMeshInfo] input 0 [M]:", verbose.stdout)
        self.assertIn("'sum': 10.0", verbose.stdout)

    def test_compare_returns_one_when_a_valid_record_has_no_plugin(self) -> None:
        old_path = self.write_record("old.json", record())
        absent = {
            "plugins": {"igMesh": {"id": PLUGIN_ID, "present": False}},
            "documents": {},
        }
        result = self.run_compare(old_path, self.write_record("absent.json", absent))
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertNotIn("Traceback", result.stderr)
        self.assertIn("MISSING", result.stdout)

    def test_compare_ignores_an_absent_plugin_without_old_objects(self) -> None:
        old = {
            "plugins": {"igMesh": {"id": PLUGIN_ID, "present": False}},
            "documents": {},
        }
        new = {"plugins": {}, "documents": {}}
        result = self.run_compare(self.write_record("old-absent.json", old), self.write_record("new.json", new))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_compare_returns_two_for_malformed_nested_record_values(self) -> None:
        old_path = self.write_record("old.json", record())
        bad_component = record()
        bad_component["plugins"]["igMesh"]["components"][0]["inputs"] = "invalid"
        bad_summary = record()
        bad_summary["documents"]["sample.gh"]["objects"][0]["inputs"][0]["summary"] = "invalid"
        for name, value in (("component.json", bad_component), ("summary.json", bad_summary)):
            with self.subTest(name=name):
                result = self.run_compare(old_path, self.write_record(name, value))
                self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                self.assertIn("not an install-test record", result.stderr)

    def test_compare_returns_two_for_a_file_that_is_not_a_record(self) -> None:
        old_path = self.write_record("old.json", record())
        bad = self.tmp / "bad.json"
        bad.write_text("[]", encoding="utf-8")
        result = self.run_compare(old_path, bad)
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn("not an install-test record", result.stderr)

    def test_pure_compare_function_returns_codes_and_prints_differences(self) -> None:
        self.assertEqual(install.compare_records(record(), record(), out=lambda _: None), 0)
        broken = record(component_id="new-guid")
        self.assertEqual(install.compare_records(record(), broken, out=lambda _: None), 1)


class RhinoPureFunctionTests(TempDirTest):
    def test_rhino_script_compiles_without_rhino(self) -> None:
        source = (REPO / "core" / "tools" / "rhino_install_test.py").read_text(encoding="utf-8")
        compile(source, "rhino_install_test.py", "exec")

    def test_load_api_reloads_harness_before_grasshopper(self) -> None:
        events = []
        harness = SimpleNamespace(Report=object())
        kernel = SimpleNamespace(
            GH_Document=object(),
            GH_RuntimeMessageLevel=object(),
            GH_SolutionMode=object(),
        )
        modules = {
            "clr": SimpleNamespace(AddReference=lambda name: events.append(("reference", name))),
            "Rhino": SimpleNamespace(),
            "System": SimpleNamespace(),
            "Grasshopper": SimpleNamespace(),
            "GH_IO.Serialization": SimpleNamespace(GH_Archive=object()),
            "Grasshopper.Kernel": kernel,
            "System.Drawing": SimpleNamespace(Color=object(), PointF=object()),
            "System.Reflection": SimpleNamespace(BindingFlags=object()),
        }

        def import_module(name, globals=None, locals=None, fromlist=(), level=0):
            events.append(("import", name))
            if name == "rhino_harness":
                self.assertIsNone(sys.modules.get("rhino_harness"))
                return harness
            return modules[name]

        with patch.dict(sys.modules, {"rhino_harness": SimpleNamespace(Report="stale")}), patch(
            "builtins.__import__", side_effect=import_module
        ):
            api = inside._load_api()
        self.assertIs(api.gsp, harness)
        self.assertLess(events.index(("import", "rhino_harness")), events.index(("import", "Grasshopper")))
        self.assertLess(events.index(("reference", "GH_IO")), events.index(("import", "Grasshopper")))

    def test_saved_structure_uses_instance_ids_and_checks_wire_counts(self) -> None:
        saved = [
            {"library_id": PLUGIN_ID, "instance": "first", "name": "Mesh Info", "inputs": [1], "outputs": [0]},
            {"library_id": PLUGIN_ID, "instance": "second", "name": "Mesh Info", "inputs": [3], "outputs": [0]},
            {"library_id": "other", "instance": "third", "inputs": [9], "outputs": [0]},
            {"library_id": PLUGIN_ID, "instance": "fourth", "inputs": None, "outputs": None},
        ]
        loaded = [
            {"instance": "second", "inputs": [{"sources": 3}], "outputs": [{"sources": 0}]},
            {"instance": "first", "inputs": [{"sources": 1}], "outputs": [{"sources": 0}]},
        ]
        self.assertEqual(inside.saved_structure_errors(saved, loaded, PLUGIN_ID), [])
        loaded[0]["inputs"] = [{"sources": 2}]
        errors = inside.saved_structure_errors(saved, loaded, PLUGIN_ID)
        self.assertTrue(any("input 0 source count 3 -> 2" in error for error in errors))
        loaded[0]["inputs"] = [{"sources": 3}, {"sources": 0}]
        errors = inside.saved_structure_errors(saved, loaded, PLUGIN_ID)
        self.assertTrue(any("inputs count 1 -> 2" in error for error in errors))

    def test_settings_parser_accepts_save_and_run_modes(self) -> None:
        path = self.tmp / "settings.json"
        run = {
            "mode": "run",
            "root": str(self.tmp),
            "plugin": {"name": "igMesh", "id": PLUGIN_ID},
            "version": "0.6.5",
            "record": "before",
            "files": [{"file": "old.gh", "path": "/tmp/old.gh", "editor": False, "allow_errors": True}],
        }
        path.write_text(json.dumps(run), encoding="utf-8")
        self.assertEqual(inside.load_settings(path)["files"], run["files"])
        save = {
            "mode": "save",
            "root": str(self.tmp),
            "plugin": {"name": "igMesh", "id": PLUGIN_ID},
            "recipe": "sample",
            "file": "new.gh",
            "path": "/tmp/new.gh",
        }
        path.write_text(json.dumps(save), encoding="utf-8")
        self.assertEqual(inside.load_settings(path)["recipe"], "sample")

    def test_default_record_name_uses_plugin_version_and_platform(self) -> None:
        self.assertEqual(inside.record_name("igMesh", "0.6.5", "macos"), "igMesh-0.6.5-macos")
        self.assertEqual(inside.record_name("a b", "0.6.5", "windows"), "a_b-0.6.5-windows")

    def test_recipe_lookup_requires_a_callable(self) -> None:
        recipe = lambda builder: builder
        self.assertIs(inside.find_recipe({"sample": recipe}, "sample"), recipe)
        with self.assertRaisesRegex(inside.SettingsError, "not a function"):
            inside.find_recipe({}, "sample")

    def test_runtime_error_check_uses_the_level_when_messages_are_empty(self) -> None:
        self.assertTrue(inside.has_runtime_error("Error", []))
        self.assertTrue(inside.has_runtime_error("GH_RuntimeMessageLevel.Error", []))
        self.assertTrue(inside.has_runtime_error("Blank", ["failure"]))
        self.assertFalse(inside.has_runtime_error("Warning", []))

    def test_package_folder_accepts_any_rhino_version_folder(self) -> None:
        self.assertTrue(inside._package_folder("C:/packages/8.7/igMesh/0.6.5/plugin.gha", "igMesh", "0.6.5"))
        self.assertTrue(inside._package_folder("/packages/8.0/igMesh/0.6.5/igMesh.gha", "igMesh", "0.6.5"))
        self.assertFalse(inside._package_folder("/packages/8.0/other/0.6.5/plugin.gha", "igMesh", "0.6.5"))

    def test_plain_helpers_count_values_and_find_missing_objects(self) -> None:
        kinds = {}
        inside.count_kind(kinds, "mesh")
        inside.count_kind(kinds, "mesh")
        self.assertEqual(kinds, {"mesh": 2})
        loaded = [SimpleNamespace(ComponentGuid="a"), SimpleNamespace(ComponentGuid="b")]
        saved = [{"guid": "a", "name": "one"}, {"guid": "a", "name": "two"}]
        self.assertEqual(inside._missing_objects(saved, loaded), [{"guid": "a", "name": "two"}])
        wrapped = SimpleNamespace(__implementation__="real")
        self.assertEqual(inside.concrete(wrapped), "real")

    def test_value_summarizer_uses_plain_numbers_text_and_empty_values(self) -> None:
        api = SimpleNamespace(Rhino=SimpleNamespace(Geometry=SimpleNamespace()))
        summary = inside.summarize(api, [3, "mesh", None, True])
        self.assertEqual(summary["count"], 4)
        self.assertEqual(summary["kinds"], {"number": 1, "text": 1, "None": 1, "bool": 1})
        self.assertEqual(summary["numbers"], 2)
        self.assertEqual(summary["sum"], 4.0)
        self.assertEqual(summary["abs"], 4.0)
        self.assertEqual((summary["min"], summary["max"]), (1.0, 3.0))
        self.assertEqual(summary["texts"], 1)
        self.assertEqual(summary["text_head"], "mesh")

    def test_chunk_readers_return_plain_saved_parameter_lists(self) -> None:
        class Chunk:
            def __init__(self, items=None, chunks=None):
                self.items = items or {}
                self.chunks = chunks or {}

            def FindChunk(self, name, index=0):
                values = self.chunks.get(name, [])
                return values[index] if index < len(values) else None

            def GetGuid(self, name):
                return self.items[name]

            def GetString(self, name):
                return self.items[name]

            def GetInt32(self, name):
                return self.items[name]

        inputs = [Chunk({"SourceCount": 2})]
        outputs = [Chunk({"SourceCount": 0}), Chunk({"SourceCount": 0})]
        container = Chunk(
            {"InstanceGuid": "instance", "Name": "Mesh Info"},
            {"param_input": inputs, "param_output": outputs},
        )
        component = Chunk(
            {"GUID": COMPONENT_ID, "Lib": PLUGIN_ID}, {"Container": [container]}
        )
        result = inside._saved_object(component)
        self.assertEqual(result["instance"], "instance")
        self.assertEqual(result["inputs"], [2])
        self.assertEqual(result["outputs"], [0, 0])
        self.assertEqual(inside._parameter_chunks(container, "param_input"), inputs)

    def test_record_writers_use_version_name_and_atomic_json(self) -> None:
        folder = self.tmp / "artifacts" / "install-test"
        record_data = record()
        with patch.object(inside.sys, "platform", "darwin"):
            path = inside._write_run_record(
                {"plugin": {"name": "igMesh"}, "record": None}, record_data, folder
            )
        self.assertEqual(path.name, "igMesh-0.6.5-macos.json")
        self.assertEqual(json.loads(path.read_text(encoding="utf-8")), record_data)
        explicit = folder / "custom.json"
        inside._write_record(explicit, record_data)
        self.assertTrue(explicit.is_file())
        self.assertFalse((folder / "custom.json.tmp").exists())


class IsolatedModeTests(unittest.TestCase):
    """The Rhino tools find their sibling module in the isolated mode of Python."""

    def test_each_rhino_tool_starts_with_the_option_i(self) -> None:
        for name in ("gsp_rhino.py", "gsp_install_test.py"):
            with self.subTest(tool=name):
                done = subprocess.run(
                    [sys.executable, "-I", str(REPO / "core" / "tools" / name), "--help"],
                    capture_output=True,
                    text=True,
                    check=False,
                    timeout=60,
                )
                self.assertEqual(done.returncode, 0, done.stderr)
                self.assertIn("usage:", done.stdout)


if __name__ == "__main__":
    unittest.main()
