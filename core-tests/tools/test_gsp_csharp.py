from __future__ import annotations

import io
import unittest
from contextlib import redirect_stdout

from gsp_test_support import TempDirTest, gsp

csharp = gsp.gsp_csharp


def parameter(
    name: str,
    kind: str,
    dtype: str | None = None,
    *,
    cols: list[int] | None = None,
    rows: int | None = None,
    optional: bool = False,
    geometry: str | None = None,
    rows_of: str | None = None,
    index_of: str | None = None,
    index_none: int | None = None,
) -> dict[str, object]:
    return {
        "name": name,
        "kind": kind,
        "dtype": dtype,
        "cols": [1] if cols is None else cols,
        "rows": rows,
        "rows_of": rows_of,
        "index_of": index_of,
        "index_none": index_none,
        "optional": optional,
        "finite": True,
        "any_value": False,
        "range": None,
        "geometry": geometry,
    }


def function(
    name: str,
    inputs: list[dict[str, object]] | None = None,
    outputs: list[dict[str, object]] | None = None,
) -> dict[str, object]:
    return {"name": name, "inputs": inputs or [], "outputs": outputs or []}


def source(*functions: dict[str, object]) -> str:
    return csharp.render_native_api({"functions": list(functions)})


class NativeApiTypeTests(unittest.TestCase):
    def test_quad_mesh_maps_to_quad_face_packing(self) -> None:
        text = source(
            function("example.quad_mesh", [parameter("mesh", "mesh", cols=[4])])
        )

        self.assertIn('bundle.AddMesh(meshMesh, "mesh", MeshFaces.Quads);', text)

    def test_index_none_is_documented_without_changing_the_csharp_array_type(self) -> None:
        indices = parameter(
            "indices", "array", "i32", cols=[1], index_of="F", index_none=-1
        )
        text = source(function("example.indices", inputs=[indices]))

        self.assertIn("index_of=F or -1", text)
        self.assertIn("int[] indices", text)

    def test_input_type_mapping_and_bundle_calls(self) -> None:
        text = source(
            function(
                "example.types",
                [
                    parameter("", "mesh", cols=[3]),
                    parameter("p", "mesh", cols=[3, 4]),
                    parameter("point", "array", "f64", cols=[3], rows=1, geometry="points"),
                    parameter("points", "array", "f64", cols=[3], geometry="points"),
                    parameter("vector", "array", "f64", cols=[3], rows=1, geometry="vectors"),
                    parameter("vectors", "array", "f64", cols=[3], geometry="vectors"),
                    parameter("transform", "array", "f64", cols=[4], rows=4, geometry="transform"),
                    parameter("real64", "scalar", "f64"),
                    parameter("real32", "scalar", "f32"),
                    parameter("int32", "scalar", "i32"),
                    parameter("int64", "scalar", "i64"),
                    parameter("flag", "scalar", "u8"),
                    parameter("text", "string", "u8"),
                    parameter("groups", "ragged", "i32"),
                    parameter("one_col", "array", "f64", cols=[2]),
                    parameter("many_cols", "array", "i32", cols=[2, 4]),
                    parameter("any_cols", "array", "u8", cols=[]),
                ],
            )
        )

        for expected in (
            "Mesh mesh,",
            "Mesh pMesh,",
            "Point3d point,",
            "IReadOnlyList<Point3d> points,",
            "Vector3d vector,",
            "IReadOnlyList<Vector3d> vectors,",
            "Transform transform,",
            "double real64,",
            "float real32,",
            "int int32,",
            "long int64,",
            "bool flag,",
            "string text,",
            "IReadOnlyList<IReadOnlyList<int>> groups,",
            "double[] oneCol,",
            "int[] manyCols, int manyColsColumns,",
            "byte[] anyCols, int anyColsColumns",
            "bundle.AddMesh(mesh, \"\", MeshFaces.Triangles);",
            "bundle.AddMesh(pMesh, \"p\", MeshFaces.Auto);",
            "bundle.AddPoint(\"point\", point);",
            "bundle.AddPoints(\"points\", points);",
            "bundle.AddVector(\"vector\", vector);",
            "bundle.AddVectors(\"vectors\", vectors);",
            "bundle.AddTransform(\"transform\", transform);",
            "bundle.Add(\"real64\", real64);",
            "bundle.Add(\"real32\", real32);",
            "bundle.Add(\"int32\", int32);",
            "bundle.Add(\"int64\", int64);",
            "bundle.Add(\"flag\", flag);",
            "bundle.Add(\"text\", text);",
            "bundle.AddRagged(\"groups\", groups);",
            "bundle.Add(\"one_col\", oneCol, oneCol.Length / 2, 2);",
            "bundle.Add(\"many_cols\", manyCols, manyCols.Length / manyColsColumns, manyColsColumns);",
            "bundle.Add(\"any_cols\", anyCols, anyCols.Length / anyColsColumns, anyColsColumns);",
        ):
            with self.subTest(expected=expected):
                self.assertIn(expected, text)
        self.assertIn("oneCol.Length % 2 != 0", text)
        self.assertIn("manyCols.Length % manyColsColumns != 0", text)
        self.assertIn("if (manyColsColumns <= 0)", text)
        self.assertIn('<param name="mesh">Native input mesh:', text)
        self.assertIn("Calls native function <c>example.types</c>", text)
        self.assertIn("Outputs: no output arrays", text)
        # A required input of a reference type gets a null check. A value type does not.
        for checked_name in ("mesh", "pMesh", "points", "vectors", "text", "groups",
                             "oneCol", "manyCols", "anyCols"):
            with self.subTest(null_check=checked_name):
                self.assertIn(f"ArgumentNullException.ThrowIfNull({checked_name});", text)
        for value_name in ("point", "vector", "transform", "real64", "int32", "flag"):
            with self.subTest(no_null_check=value_name):
                self.assertNotIn(f"ArgumentNullException.ThrowIfNull({value_name});", text)

    def test_output_type_mapping_and_getters(self) -> None:
        text = source(
            function(
                "example.outputs",
                outputs=[
                    parameter("", "mesh", cols=[3, 4]),
                    parameter("point", "array", "f64", cols=[3], rows=1, geometry="points"),
                    parameter("points", "array", "f64", cols=[3], geometry="points"),
                    parameter("vector", "array", "f64", cols=[3], rows=1, geometry="vectors"),
                    parameter("vectors", "array", "f64", cols=[3], geometry="vectors"),
                    parameter("transform", "array", "f64", cols=[4], rows=4, geometry="transform"),
                    parameter("real64", "scalar", "f64"),
                    parameter("real32", "scalar", "f32"),
                    parameter("int32", "scalar", "i32"),
                    parameter("int64", "scalar", "i64"),
                    parameter("flag", "scalar", "u8"),
                    parameter("text", "string", "u8"),
                    parameter("groups", "ragged", "i32"),
                    parameter("doubles", "array", "f64", cols=[2]),
                    parameter("floats", "array", "f32", cols=[3]),
                    parameter("ints", "array", "i32", cols=[4]),
                    parameter("longs", "array", "i64", cols=[5]),
                    parameter("bytes", "array", "u8", cols=[6]),
                    parameter("matrix", "array", "f64", cols=[2, 3]),
                ],
            )
        )

        for expected in (
            "public Mesh Mesh { get; }",
            "public Point3d Point { get; }",
            "public Point3d[] Points { get; }",
            "public Vector3d Vector { get; }",
            "public Vector3d[] Vectors { get; }",
            "public Transform Transform { get; }",
            "public double Real64 { get; }",
            "public float Real32 { get; }",
            "public int Int32 { get; }",
            "public long Int64 { get; }",
            "public bool Flag { get; }",
            "public string Text { get; }",
            "public int[][] Groups { get; }",
            "public double[] Doubles { get; }",
            "public float[] Floats { get; }",
            "public int[] Ints { get; }",
            "public long[] Longs { get; }",
            "public byte[] Bytes { get; }",
            "public double[] Matrix { get; }",
            "GetMesh(\"\")",
            "GetPoint(\"point\")",
            "GetPoints(\"points\")",
            "GetVector(\"vector\")",
            "GetVectors(\"vectors\")",
            "GetTransform(\"transform\")",
            "GetDouble(\"real64\")",
            "GetFloat(\"real32\")",
            "GetInt(\"int32\")",
            "GetLong(\"int64\")",
            "GetBool(\"flag\")",
            "GetString(\"text\")",
            "GetRaggedInts(\"groups\")",
            "GetDoubles(\"doubles\", 2)",
            "GetFloats(\"floats\", 3)",
            "GetInts(\"ints\", 4)",
            "GetLongs(\"longs\", 5)",
            "GetBytes(\"bytes\", 6)",
            "GetDoubles(\"matrix\")",
            "public int MatrixColumns { get; }",
            "gspOutput.Cols(\"matrix\")",
            "public IReadOnlyList<string> Warnings { get; }",
        ):
            with self.subTest(expected=expected):
                self.assertIn(expected, text)

    def test_optional_inputs_are_last_and_are_added_only_when_present(self) -> None:
        text = source(
            function(
                "example.optional",
                [
                    parameter("value", "scalar", "i32", optional=True),
                    parameter("points", "array", "f64", cols=[3], geometry="points", optional=True),
                    parameter("one_point", "array", "f64", cols=[3], rows=1, geometry="points", optional=True),
                    parameter("transform", "array", "f64", cols=[4], rows=4, geometry="transform", optional=True),
                    parameter("matrix", "array", "f64", cols=[2, 4], optional=True),
                    parameter("scale", "scalar", "f64"),
                ],
            )
        )

        signature = "internal static OptionalResult Optional(double scale, int? @value = null, IReadOnlyList<Point3d>? points = null, Point3d? onePoint = null, Transform? transform = null, double[]? matrix = null, int? matrixColumns = null)"
        self.assertIn(signature, text)
        self.assertIn("bundle.Add(\"value\", @value.Value);", text)
        self.assertIn("bundle.AddPoints(\"points\", points);", text)
        self.assertIn("bundle.AddPoint(\"one_point\", onePoint.Value);", text)
        self.assertIn("bundle.AddTransform(\"transform\", transform.Value);", text)
        self.assertIn("bundle.Add(\"matrix\", matrix, matrix.Length / matrixColumns.Value, matrixColumns.Value);", text)
        self.assertIn("if (matrix is null)", text)
        self.assertIn("Column count was set without array data.", text)

    def test_one_column_arrays_need_no_length_divisibility_check(self) -> None:
        text = source(
            function(
                "example.scalar_array",
                [parameter("values", "array", "f64", cols=[1])],
            )
        )

        self.assertIn('bundle.Add("values", values, values.Length, 1);', text)
        self.assertNotIn("Length % 1", text)

    def test_optional_outputs_are_nullable_and_checked_with_has(self) -> None:
        text = source(
            function(
                "example.optional",
                outputs=[
                    parameter("", "mesh", cols=[3, 4], optional=True),
                    parameter("groups", "ragged", "i32", optional=True),
                    parameter("point", "array", "f64", cols=[3], rows=1, geometry="points", optional=True),
                    parameter("points", "array", "f64", cols=[3], geometry="points", optional=True),
                    parameter("array", "array", "i32", cols=[1], optional=True),
                    parameter("matrix", "array", "f64", cols=[2, 4], optional=True),
                ],
            )
        )

        for expected in (
            "public Mesh? Mesh { get; }",
            "public int[][]? Groups { get; }",
            "public Point3d? Point { get; }",
            "public Point3d[]? Points { get; }",
            "public int[]? Array { get; }",
            "public double[]? Matrix { get; }",
            "public int? MatrixColumns { get; }",
            "gspOutput.Has(\"V\") ? gspOutput.GetMesh(\"\") : null",
            "gspOutput.Has(\"groups.values\") ? gspOutput.GetRaggedInts(\"groups\") : null",
            "gspOutput.Has(\"point\") ? gspOutput.GetPoint(\"point\") : null",
            "gspOutput.Has(\"points\") ? gspOutput.GetPoints(\"points\") : null",
            "gspOutput.Has(\"array\") ? gspOutput.GetInts(\"array\", 1) : null",
            "gspOutput.Has(\"matrix\") ? gspOutput.GetDoubles(\"matrix\") : null",
            "gspOutput.Has(\"matrix\") ? checked((int)gspOutput.Cols(\"matrix\")) : null",
        ):
            with self.subTest(expected=expected):
                self.assertIn(expected, text)


class NativeApiNameTests(unittest.TestCase):
    def test_method_and_parameter_names_follow_declared_rules(self) -> None:
        text = source(
            function(
                "example.mesh_centroid",
                [parameter("max_iterations", "scalar", "i32"), parameter("S", "scalar", "f64")],
                [parameter("is_closed", "scalar", "u8"), parameter("PD1", "array", "f64", cols=[3])],
            )
        )

        self.assertIn("MeshCentroidResult MeshCentroid(int maxIterations, double s)", text)
        self.assertIn("public bool IsClosed { get; }", text)
        self.assertIn("public double[] PD1 { get; }", text)

    def test_keyword_parameters_are_escaped(self) -> None:
        text = source(
            function(
                "example.keyword",
                [
                    parameter("class", "scalar", "i32"),
                    parameter("file", "array", "f64", cols=[2]),
                ],
            )
        )

        self.assertIn("Keyword(int @class, double[] @file)", text)
        self.assertIn('bundle.Add("class", @class);', text)
        self.assertIn("nameof(@file)", text)

    def test_keyword_array_variable_is_escaped_in_nameof(self) -> None:
        text = source(function("example.keyword", [parameter("class", "array", "f64", cols=[2])]))

        self.assertIn("nameof(@class)", text)
        self.assertIn("double[] @class", text)

    def test_mesh_prefix_controls_parameter_and_property_names(self) -> None:
        text = source(
            function(
                "example.mesh",
                [parameter("p", "mesh", cols=[3])],
                [parameter("p", "mesh", cols=[3, 4])],
            )
        )

        self.assertIn("Mesh pMesh)", text)
        self.assertIn('bundle.AddMesh(pMesh, "p", MeshFaces.Triangles);', text)
        self.assertIn("public Mesh PMesh { get; }", text)
        self.assertIn('GetMesh("p")', text)

    def test_invalid_identifier_reports_function_name_and_reason(self) -> None:
        with self.assertRaisesRegex(csharp.GenerationError, "example.bad.*has space.*not a valid C# identifier"):
            source(function("example.bad", outputs=[parameter("has space", "scalar", "i32")]))

    def test_input_name_collision_reports_both_names_and_reason(self) -> None:
        with self.assertRaisesRegex(csharp.GenerationError, "a_b.*a_B.*both produce identifier 'aB'"):
            source(function("example.collision", [parameter("a_b", "scalar", "i32"), parameter("a_B", "scalar", "i32")]))

    def test_output_name_collision_reports_both_names_and_reason(self) -> None:
        with self.assertRaisesRegex(csharp.GenerationError, "is_closed.*isClosed.*both produce identifier 'IsClosed'"):
            source(function("example.collision", outputs=[parameter("is_closed", "scalar", "u8"), parameter("isClosed", "scalar", "u8")]))

    def test_warnings_is_reserved_output_property(self) -> None:
        with self.assertRaisesRegex(csharp.GenerationError, "warnings.*Warnings.*both produce identifier 'Warnings'"):
            source(function("example.collision", outputs=[parameter("warnings", "scalar", "i32")]))

    def test_method_collisions_name_both_native_functions(self) -> None:
        with self.assertRaisesRegex(csharp.GenerationError, "example.aB.*example.a_b.*method name 'AB'"):
            source(function("example.a_b"), function("example.aB"))

    def test_class_name_collision_is_rejected(self) -> None:
        with self.assertRaisesRegex(csharp.GenerationError, "NativeApi class"):
            source(function("example.native_api"))

    def test_result_class_name_cannot_be_an_output_property(self) -> None:
        with self.assertRaisesRegex(csharp.GenerationError, "result class name.*a_result.*AResult"):
            source(
                function(
                    "example.a",
                    outputs=[parameter("a_result", "scalar", "i32")],
                )
            )

    def test_malformed_geometry_reports_generation_error(self) -> None:
        point = parameter("point", "array", "f64", cols=[3])
        point["geometry"] = {"not": "a string"}

        with self.assertRaisesRegex(csharp.GenerationError, "example.bad.*point.*unknown geometry"):
            source(function("example.bad", inputs=[point]))


class NativeApiOutputTests(unittest.TestCase):
    def test_output_is_sorted_utf8_lf_and_has_final_newline(self) -> None:
        description = {"functions": [function("zeta.zeta"), function("gsp.describe"), function("alpha.alpha")]}

        first = csharp.render_native_api(description)
        second = csharp.render_native_api(description)

        self.assertEqual(first, second)
        self.assertLess(first.index("AlphaResult"), first.index("ZetaResult"))
        self.assertNotIn("DescribeResult", first)
        self.assertTrue(first.endswith("\n"))
        self.assertNotIn("\r", first)
        self.assertFalse(first.encode("utf-8").startswith(b"\xef\xbb\xbf"))
        self.assertIn("// Written by `python3 core/tools/gsp.py interface`.", first)
        self.assertIn("// Do not edit this file by hand.", first)


class InterfaceArtifactTests(TempDirTest):
    def setUp(self) -> None:
        super().setUp()
        self.description = {
            "functions": [function("example.ready", outputs=[parameter("value", "scalar", "f64")])]
        }
        self.interface = "# Native function interface\n"
        self.expected_api = csharp.render_native_api(self.description)

    def run_check(self) -> tuple[int, str]:
        output = io.StringIO()
        with redirect_stdout(output):
            code = csharp.run_interface(self.tmp, self.description, self.interface, check=True, stdout=False)
        return code, output.getvalue()

    def write_current_files(self) -> None:
        (self.tmp / "INTERFACE.md").write_text(self.interface, encoding="utf-8")
        api_path = self.tmp / "plugin" / csharp.API_NAME
        api_path.parent.mkdir(parents=True, exist_ok=True)
        api_path.write_text(self.expected_api, encoding="utf-8")

    def test_check_accepts_current_files_after_line_ending_normalization(self) -> None:
        self.write_current_files()
        (self.tmp / "INTERFACE.md").write_bytes(self.interface.replace("\n", "\r\n").encode())
        (self.tmp / "plugin" / csharp.API_NAME).write_bytes(self.expected_api.replace("\n", "\r\n").encode())

        code, output = self.run_check()

        self.assertEqual(code, 0)
        self.assertIn("INTERFACE.md and plugin/NativeApi.g.cs are current", output)

    def test_check_reports_both_missing_files(self) -> None:
        code, output = self.run_check()

        self.assertEqual(code, 1)
        self.assertIn("INTERFACE.md is missing", output)
        self.assertIn("plugin/NativeApi.g.cs is missing", output)
        self.assertIn("python3 core/tools/gsp.py interface", output)

    def test_check_reports_changed_generated_file(self) -> None:
        self.write_current_files()
        api_path = self.tmp / "plugin" / csharp.API_NAME
        api_path.write_text(self.expected_api.replace("NativeApi", "ChangedApi", 1), encoding="utf-8")

        code, output = self.run_check()

        self.assertEqual(code, 1)
        self.assertIn("plugin/NativeApi.g.cs differs at line 1", output)

    def test_check_reports_changed_interface_independently(self) -> None:
        self.write_current_files()
        (self.tmp / "INTERFACE.md").write_text("# Stale interface\n", encoding="utf-8")

        code, output = self.run_check()

        self.assertEqual(code, 1)
        self.assertIn("INTERFACE.md differs at line 1", output)
        self.assertNotIn("NativeApi.g.cs differs", output)

    def test_check_scans_plugin_calls_and_ignores_bin_and_generated_file(self) -> None:
        self.write_current_files()
        plugin = self.tmp / "plugin"
        (plugin / "Example.cs").write_text(
            'Native\n  .CallRaw("bad");\n', encoding="utf-8"
        )
        ignored = plugin / "bin" / "Generated.cs"
        ignored.parent.mkdir()
        ignored.write_text('Native.Call("ignored");\n', encoding="utf-8")
        generated = plugin / csharp.API_NAME
        generated.write_text(self.expected_api + 'Native.Call("generated");\n', encoding="utf-8")

        code, output = self.run_check()

        self.assertEqual(code, 1)
        self.assertIn("plugin/Example.cs:1", output)
        self.assertIn("use NativeApi", output)
        self.assertNotIn("Generated.cs", output)

    def test_default_command_writes_both_files(self) -> None:
        output = io.StringIO()
        with redirect_stdout(output):
            code = csharp.run_interface(
                self.tmp, self.description, self.interface, check=False, stdout=False
            )

        self.assertEqual(code, 0)
        # The tool writes UTF-8. A read without an encoding uses the code page of the system
        # on Windows (cp1252 on the CI machines) and fails for the character "×".
        self.assertEqual(
            (self.tmp / "INTERFACE.md").read_text(encoding="utf-8"), self.interface
        )
        self.assertEqual(
            (self.tmp / "plugin" / csharp.API_NAME).read_text(encoding="utf-8"),
            self.expected_api,
        )
        self.assertIn("wrote INTERFACE.md", output.getvalue())
        self.assertIn("wrote plugin/NativeApi.g.cs", output.getvalue())

    def test_stdout_writes_utf8_bytes_with_a_cp1252_stream(self) -> None:
        raw = io.BytesIO()
        stream = io.TextIOWrapper(raw, encoding="cp1252", newline="")
        interface = "| V: any × 3 |\n"
        with redirect_stdout(stream):
            code = csharp.run_interface(
                self.tmp, self.description, interface, check=False, stdout=True
            )
        stream.flush()

        self.assertEqual(code, 0)
        self.assertEqual(raw.getvalue(), interface.encode("utf-8"))

    def test_gsp_plugin_directory_property_selects_destination(self) -> None:
        (self.tmp / "Directory.Build.props").write_text(
            "<Project><PropertyGroup><GspPluginDir>custom/plugin</GspPluginDir></PropertyGroup></Project>",
            encoding="utf-8",
        )

        with redirect_stdout(io.StringIO()):
            csharp.run_interface(self.tmp, self.description, self.interface, check=False, stdout=False)

        self.assertTrue((self.tmp / "custom/plugin" / csharp.API_NAME).is_file())


if __name__ == "__main__":
    unittest.main()
