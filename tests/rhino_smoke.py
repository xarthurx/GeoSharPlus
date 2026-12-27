"""The Rhino test of the example plugin. Rhino 8 runs this script with Python 3.

Run it from a terminal, with Rhino 8 open:

    python3 core/tools/gsp_rhino.py

The script loads the plugin from artifacts/plugin/, solves each component in a Grasshopper
document that is not shown, and compares the results with values from a different source.
The report is artifacts/rhino-test/report.txt.

Build the plugin first: python3 core/tools/gsp.py check
"""

import math
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOLS = os.path.join(ROOT, "core", "tools")
if TOOLS not in sys.path:
    sys.path.insert(0, TOOLS)
# Rhino keeps the modules of an earlier run. Load the harness again, so that a change in
# it has an effect.
sys.modules.pop("rhino_harness", None)

import Rhino
import rhino_harness as gsp

CUBE_VERTICES = [
    (0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0),
    (0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1),
]  # fmt: skip
CUBE_QUADS = [
    (0, 3, 2, 1),
    (4, 5, 6, 7),
    (0, 1, 5, 4),
    (1, 2, 6, 5),
    (2, 3, 7, 6),
    (3, 0, 4, 7),
]
# The neighbors of a cube vertex are the three vertices that differ in one coordinate.
CUBE_NEIGHBORS = [
    [1, 3, 4],
    [0, 2, 5],
    [1, 3, 6],
    [0, 2, 7],
    [0, 5, 7],
    [1, 4, 6],
    [2, 5, 7],
    [3, 4, 6],
]
OCTAHEDRON_VERTICES = [
    (1, 0, 0),
    (-1, 0, 0),
    (0, 1, 0),
    (0, -1, 0),
    (0, 0, 1),
    (0, 0, -1),
]
OCTAHEDRON_FACES = [
    (4, 0, 2), (4, 2, 1), (4, 1, 3), (4, 3, 0),
    (5, 2, 0), (5, 1, 2), (5, 3, 1), (5, 0, 3),
]  # fmt: skip


def cube():
    return gsp.make_mesh(CUBE_VERTICES, CUBE_QUADS)


def octahedron():
    return gsp.make_mesh(OCTAHEDRON_VERTICES, OCTAHEDRON_FACES)


def point(x, y, z):
    return Rhino.Geometry.Point3d(float(x), float(y), float(z))


def main():
    report = gsp.Report(ROOT)
    try:
        plugin = gsp.Plugin(ROOT, report)
    except Exception as error:  # noqa: BLE001
        failure = error

        def plugin_load():
            raise failure

        report.run("the plugin loads in Rhino", plugin_load)
        report.finish()
        return

    report.run(
        "the native library loads in Rhino", lambda: plugin.check_native_library(report)
    )
    report.run(
        "Grasshopper can make each component", lambda: plugin.check_components(report)
    )
    report.run(
        "a mesh keeps its data in the Rhino adapter",
        lambda: plugin.check_mesh_adapter(report),
    )
    report.run(
        "each input type of the harness keeps its value",
        lambda: plugin.check_input_types(report),
    )

    def mesh_centroid_of_a_cube():
        solved = plugin.solve("MeshCentroidComponent", [cube()])
        solved.expect_no_messages()
        gsp.expect_point(solved.value(0), (0.5, 0.5, 0.5), "the centroid")
        gsp.expect_close(solved.value(1), 6.0, "the area")

    def mesh_centroid_keeps_double_precision():
        # One quad and one triangle. The coordinates have no exact single-precision value.
        mesh = gsp.make_mesh(
            [
                (0.1, 0.2, 0.3),
                (1.1, 0.2, 0.3),
                (1.1, 1.2, 0.3),
                (0.1, 1.2, 0.3),
                (2.1, 0.2, 0.3),
            ],
            [(0, 1, 2, 3), (1, 4, 2)],
        )
        solved = plugin.solve("MeshCentroidComponent", [mesh])
        solved.expect_no_messages()
        # The centroid of the square has the weight 1. The centroid of the triangle has
        # the weight 0.5.
        x = (0.6 * 1.0 + (1.1 + 2.1 + 1.1) / 3.0 * 0.5) / 1.5
        y = (0.7 * 1.0 + (0.2 + 0.2 + 1.2) / 3.0 * 0.5) / 1.5
        gsp.expect_point(solved.value(0), (x, y, 0.3), "the centroid")
        gsp.expect_close(solved.value(1), 1.5, "the area")

    def vertex_normals_of_an_octahedron():
        solved = plugin.solve("VertexNormalsComponent", [octahedron()])
        solved.expect_no_messages()
        normals = solved.values(0)
        gsp.expect_equal(len(normals), 6, "the normal count")
        # On a regular octahedron about the origin, the normal of a vertex is its position.
        for index, vertex in enumerate(OCTAHEDRON_VERTICES):
            gsp.expect_point(normals[index], vertex, f"normal {index}")

    def vertex_normals_of_a_quad_mesh():
        # The component sends triangles. Each quad of the cube becomes two triangles.
        solved = plugin.solve("VertexNormalsComponent", [cube()])
        solved.expect_no_messages()
        normals = solved.values(0)
        gsp.expect_equal(len(normals), 8, "the normal count")
        for index, normal in enumerate(normals):
            gsp.expect_close(normal.Length, 1.0, f"the length of normal {index}")

    def triangle_mode_handles_unconverted_quads():
        cases = [
            (
                "(4,4,6,7)",
                (4, 4, 6, 7),
                (),
                [0, 1, 2, 4, 6, 7, 8, 9, 11, 0, 2, 3, 9, 10, 11],
                [0, 1, 2, 0, 2],
                "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has three different vertices and is used as one triangle.",
            ),
            (
                "(4,5,5,7)",
                (4, 5, 5, 7),
                (),
                [0, 1, 2, 5, 7, 4, 8, 9, 11, 0, 2, 3, 9, 10, 11],
                [0, 1, 2, 0, 2],
                "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has three different vertices and is used as one triangle.",
            ),
            (
                "(4,5,6,4)",
                (4, 5, 6, 4),
                (),
                [0, 1, 2, 4, 5, 6, 8, 9, 11, 0, 2, 3, 9, 10, 11],
                [0, 1, 2, 0, 2],
                "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has three different vertices and is used as one triangle.",
            ),
            (
                "(4,5,4,7)",
                (4, 5, 4, 7),
                (),
                [0, 1, 2, 4, 5, 4, 8, 9, 11, 0, 2, 3, 4, 4, 7, 9, 10, 11],
                [0, 1, 2, 0, 1, 2],
                "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has no area, and its triangles have no area.",
            ),
            (
                "(4,5,6,5)",
                (4, 5, 6, 5),
                (),
                [0, 1, 2, 4, 5, 5, 8, 9, 11, 0, 2, 3, 5, 6, 5, 9, 10, 11],
                [0, 1, 2, 0, 1, 2],
                "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has no area, and its triangles have no area.",
            ),
            (
                "(4,4,4,7)",
                (4, 4, 4, 7),
                (),
                [0, 1, 2, 4, 4, 4, 8, 9, 11, 0, 2, 3, 4, 4, 7, 9, 10, 11],
                [0, 1, 2, 0, 1, 2],
                "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has no area, and its triangles have no area.",
            ),
            (
                "(4,5,5,4)",
                (4, 5, 5, 4),
                (),
                [0, 1, 2, 4, 5, 5, 8, 9, 11, 0, 2, 3, 4, 5, 4, 9, 10, 11],
                [0, 1, 2, 0, 1, 2],
                "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has no area, and its triangles have no area.",
            ),
            (
                "(4,5,4,5)",
                (4, 5, 4, 5),
                (),
                [0, 1, 2, 4, 5, 4, 8, 9, 11, 0, 2, 3, 4, 4, 5, 9, 10, 11],
                [0, 1, 2, 0, 1, 2],
                "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has no area, and its triangles have no area.",
            ),
            (
                "two pairs at one place",
                (4, 5, 6, 7),
                ((4, 6), (5, 7)),
                [0, 1, 2, 4, 5, 6, 8, 9, 11, 0, 2, 3, 4, 6, 7, 9, 10, 11],
                [0, 1, 2, 0, 1, 2],
                "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has no area, and its triangles have no area.",
            ),
            (
                "four vertices at one place",
                (4, 5, 6, 7),
                ((4, 5, 6, 7),),
                [0, 1, 2, 4, 5, 6, 8, 9, 11, 0, 2, 3, 4, 6, 7, 9, 10, 11],
                [0, 1, 2, 0, 1, 2],
                "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has no area, and its triangles have no area.",
            ),
        ]
        base_vertices = [
            (0, 0, 0),
            (2, 0, 0),
            (1.5, 1, 0),
            (0, 1.5, 0),
            (2, 0, 0),
            (3, 0, 0),
            (3, 1, 0),
            (2, 1, 0),
            (5, 0, 0),
            (7, 0, 0),
            (8, 2, 0),
            (5, 1, 0),
        ]
        triangle_mode = gsp.System.Enum.Parse(
            plugin.find_type("Gsp.MeshFaces"), "Triangles"
        )
        for name, middle_face, groups, expected_rows, expected_sources, expected_warning in cases:
            vertices = list(base_vertices)
            for group in groups:
                shared_point = vertices[group[0]]
                for index in group[1:]:
                    vertices[index] = shared_point
            mesh = gsp.make_mesh(
                vertices, [(0, 1, 2, 3), middle_face, (8, 9, 10, 11)]
            )

            solved = plugin.solve("VertexNormalsComponent", [mesh])
            gsp.expect(
                not solved.errors,
                f"{name}: VertexNormalsComponent errors are {solved.errors!r}",
            )
            gsp.expect(
                expected_warning in solved.warnings,
                f"{name}: expected warning {expected_warning!r} in {solved.warnings!r}",
            )

            reference = gsp.triangulated_mesh(mesh)
            raw_rows = list(reference.Faces.ToIntArray(False))
            reference_rows = [
                value
                for offset in range(0, len(raw_rows), 4)
                for value in raw_rows[offset : offset + 3]
            ]
            gsp.expect_equal(
                reference_rows, expected_rows, f"{name}: harness triangle rows"
            )
            gsp.expect_equal(
                gsp.triangle_source_faces(mesh),
                expected_sources,
                f"{name}: harness source faces",
            )

            bundle = gsp.System.Activator.CreateInstance(
                plugin.find_type("Gsp.Bundle")
            )
            plugin.call_static(
                "Gsp.BundleRhinoExtensions", "AddMesh", bundle, mesh, "", triangle_mode
            )
            entries = {
                str(plugin.get(entry, "Name")): entry
                for entry in plugin.get(bundle, "Entries")
            }
            face_entry = entries["F"]
            gsp.expect_equal(
                int(plugin.get(face_entry, "Cols")),
                3,
                f"{name}: adapter F columns",
            )
            gsp.expect_equal(
                list(plugin.get(face_entry, "Data")),
                expected_rows,
                f"{name}: adapter triangle rows",
            )
            adapter_sources = plugin.call_static(
                "Gsp.BundleRhinoExtensions", "TriangleSourceFaces", mesh
            )
            gsp.expect_equal(
                list(adapter_sources), expected_sources, f"{name}: adapter source faces"
            )

        regular_quads = gsp.make_mesh(
            [(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0), (2, 0, 0), (2, 1, 0)],
            [(0, 1, 2, 3), (1, 4, 5, 2)],
        )
        regular_solved = plugin.solve("VertexNormalsComponent", [regular_quads])
        gsp.expect(
            not any("Rhino cannot split" in warning for warning in regular_solved.warnings),
            f"regular quads: unexpected warning in {regular_solved.warnings!r}",
        )

    def vertex_adjacency_of_a_cube():
        solved = plugin.solve("VertexAdjacencyComponent", [cube()])
        solved.expect_no_messages()
        gsp.expect_equal(
            solved.branches(0), CUBE_NEIGHBORS, "the neighbors of the cube vertices"
        )

    def vertex_adjacency_warns_for_an_unreferenced_vertex():
        mesh = gsp.make_mesh(
            [(0, 0, 0), (1, 0, 0), (0, 1, 0), (2, 2, 2)], [(0, 1, 2)]
        )
        solved = plugin.solve("VertexAdjacencyComponent", [mesh])
        gsp.expect_equal(
            solved.warnings,
            ["1 vertex has no incident face; its adjacency list is empty."],
            "the unreferenced vertex warning",
        )
        gsp.expect_equal(solved.branches(0), [[1, 2], [0, 2], [0, 1], []], "adjacency")

    def transform_points():
        points = [point(1, 2, 3), point(-1, 0, 2)]
        move = Rhino.Geometry.Transform.Translation(5.0, -3.0, 2.0)
        solved = plugin.solve("TransformPointsComponent", [points, move])
        solved.expect_no_messages()
        moved = solved.values(0)
        gsp.expect_equal(len(moved), 2, "the point count")
        gsp.expect_point(moved[0], (6, -1, 5), "point 0 after the translation")
        gsp.expect_point(moved[1], (4, -3, 4), "point 1 after the translation")

        turn = Rhino.Geometry.Transform.Rotation(
            math.pi / 2.0, Rhino.Geometry.Vector3d.ZAxis, Rhino.Geometry.Point3d.Origin
        )
        solved = plugin.solve(
            "TransformPointsComponent", [[point(1, 0, 2), point(0, 1, -1)], turn]
        )
        solved.expect_no_messages()
        turned = solved.values(0)
        gsp.expect_point(turned[0], (0, 1, 2), "point 0 after the rotation")
        gsp.expect_point(turned[1], (-1, 0, -1), "point 1 after the rotation")

    def a_native_error_shows_on_the_component():
        # The last row of this matrix is not (0, 0, 0, 1), so the native function refuses it.
        matrix = Rhino.Geometry.Transform.Identity
        matrix.M30 = 1.0
        solved = plugin.solve("TransformPointsComponent", [[point(1, 2, 3)], matrix])
        gsp.expect_equal(
            len(solved.errors), 1, "the count of error messages on the component"
        )
        gsp.expect(
            "M is not an affine transformation" in solved.errors[0],
            "the error message is: " + solved.errors[0],
        )
        gsp.expect_equal(
            solved.values(0), [], "the output of a component with an error"
        )

    def mesh_summary():
        solved = plugin.solve("MeshSummaryComponent", [cube()])
        solved.expect_no_messages()
        gsp.expect_equal(solved.value(0), "mesh: 8 vertices, 6 faces", "the summary")
        gsp.expect_equal(solved.value(1), True, "the closed flag of a cube")

        solved = plugin.solve("MeshSummaryComponent", [cube(), "solid"])
        solved.expect_no_messages()
        gsp.expect_equal(
            solved.value(0), "solid: 8 vertices, 6 faces", "the summary with a label"
        )

        sheet = gsp.make_mesh(
            [(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0)], [(0, 1, 2, 3)]
        )
        solved = plugin.solve("MeshSummaryComponent", [sheet])
        solved.expect_no_messages()
        gsp.expect_equal(solved.value(1), False, "the closed flag of one quad")

    def smooth_scalar():
        field = [float(vertex[0]) for vertex in OCTAHEDRON_VERTICES]
        # The neighbors of each vertex have the values 0, 0, 0, 0 or 1, -1, 0, 0.
        solved = plugin.solve("SmoothScalarComponent", [octahedron(), field])
        solved.expect_no_messages()
        gsp.expect_equal(solved.values(0), [0.0] * 6, "the field after 1 iteration")

        solved = plugin.solve("SmoothScalarComponent", [octahedron(), field, 0])
        solved.expect_no_messages()
        gsp.expect_equal(solved.values(0), field, "the field after 0 iterations")

    def sample_points():
        solved = plugin.solve("SamplePointsComponent", [cube(), 16, 42])
        solved.expect_no_messages()
        points, faces = solved.values(0), solved.values(1)
        gsp.expect_equal(len(points), 16, "the point count")
        gsp.expect_equal(len(faces), 16, "the count of face indices")
        for index, sample in enumerate(points):
            xyz = (sample.X, sample.Y, sample.Z)
            inside = all(-1e-12 <= value <= 1.0 + 1e-12 for value in xyz)
            on_a_side = any(
                abs(value) <= 1e-12 or abs(value - 1.0) <= 1e-12 for value in xyz
            )
            gsp.expect(
                inside and on_a_side,
                f"point {index} is not on the cube surface: {xyz!r}",
            )
        # The cube has 12 triangles after the component splits its quads.
        gsp.expect(
            all(0 <= face < 12 for face in faces),
            f"a face index is not from 0 to 11: {faces!r}",
        )

        again = plugin.solve("SamplePointsComponent", [cube(), 16, 42])
        same = [(p.X, p.Y, p.Z) for p in again.values(0)] == [
            (p.X, p.Y, p.Z) for p in points
        ]
        gsp.expect(same, "the same seed gives different points")
        other = plugin.solve("SamplePointsComponent", [cube(), 16, 43])
        different = [(p.X, p.Y, p.Z) for p in other.values(0)] != [
            (p.X, p.Y, p.Z) for p in points
        ]
        gsp.expect(different, "a different seed gives the same points")

    report.run("Mesh Centroid: a unit cube", mesh_centroid_of_a_cube)
    report.run(
        "Mesh Centroid: double-precision vertices, a quad and a triangle",
        mesh_centroid_keeps_double_precision,
    )
    report.run("Vertex Normals: a regular octahedron", vertex_normals_of_an_octahedron)
    report.run(
        "Vertex Normals: a quad mesh becomes triangles", vertex_normals_of_a_quad_mesh
    )
    report.run(
        "Vertex Normals: Rhino leaves some quads unconverted",
        triangle_mode_handles_unconverted_quads,
    )
    report.run("Vertex Adjacency: a unit cube", vertex_adjacency_of_a_cube)
    report.run(
        "Vertex Adjacency: an unreferenced vertex warning",
        vertex_adjacency_warns_for_an_unreferenced_vertex,
    )
    report.run("Transform Points: a translation and a rotation", transform_points)
    report.run(
        "Transform Points: a native error shows on the component",
        a_native_error_shows_on_the_component,
    )
    report.run("Mesh Summary: a closed mesh, a label and an open mesh", mesh_summary)
    report.run("Smooth Scalar: a field on an octahedron", smooth_scalar)
    report.run("Sample Points: points on a cube, with a seed", sample_points)
    report.finish()


main()
