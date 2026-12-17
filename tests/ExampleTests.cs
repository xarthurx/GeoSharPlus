#nullable enable

using System;
using Gsp;
using Xunit;

namespace GspExample.Tests;

// The tests of the example plugin. Each test calls one native function through GspCase.Call
// and asserts a result that comes from an independent source. In record mode, each call
// also writes a case file to tests/cases/.
public class ExampleTests {
  [Fact]
  public void MeshCentroidOfUnitCubeWithQuads() {
    Bundle output = GspCase.Call("example.mesh_centroid", "unit_cube_quads", ExampleShapes.Cube());
    AssertValues(new double[] { 0.5, 0.5, 0.5 }, output.GetDoubles("centroid", 3));
    Assert.Equal(6.0, output.GetDouble("area"), 12);
  }

  [Fact]
  public void MeshCentroidOfUnitCubeWithTriangles() {
    Bundle output = GspCase.Call(
        "example.mesh_centroid", "unit_cube_triangles", ExampleShapes.Cube(triangles: true));
    AssertValues(new double[] { 0.5, 0.5, 0.5 }, output.GetDoubles("centroid", 3));
    Assert.Equal(6.0, output.GetDouble("area"), 12);
  }

  [Fact]
  public void MeshCentroidRejectsOutOfRangeFaceIndex() {
    Bundle input = ExampleShapes.Cube();
    int[] faces = input.GetInts("F", 4);
    faces[0] = 8;
    GspCase.CallExpectError(
        "example.mesh_centroid", "bad_face_index", input,
        "face 0 has the vertex index 8, but the mesh has 8 vertices");
  }

  [Fact]
  public void MeshCentroidRejectsFiveFaceColumns() {
    Bundle input = new Bundle()
        .Add("V", ExampleShapes.Vertices(), 8, 3)
        .Add("F", new int[] { 0, 1, 2, 3, 4 }, 1, 5);
    GspCase.CallExpectError(
        "example.mesh_centroid", "five_face_columns", input,
        "F must have 3 or 4 columns, but it has 5");
  }

  [Fact]
  public void MeshCentroidRejectsMeshWithoutFaces() {
    Bundle input = new Bundle()
        .Add("V", ExampleShapes.Vertices(), 8, 3)
        .Add("F", Array.Empty<int>(), 0, 3);
    GspCase.CallExpectError(
        "example.mesh_centroid", "no_faces", input, "the mesh has no faces");
  }

  [Fact]
  public void VertexNormalsOnRegularOctahedronMatchItsVertexDirections() {
    Bundle output = GspCase.Call(
        "example.vertex_normals", "regular_octahedron", ExampleShapes.Octahedron());
    double[] normals = output.GetDoubles("N", 3);
    double[] directions = ExampleShapes.Octahedron().GetDoubles("V", 3);
    Assert.Equal(directions.Length, normals.Length);
    for (int i = 0; i < normals.Length; i++) {
      Assert.Equal(directions[i], normals[i], 12);
    }
  }

  [Fact]
  public void VertexAdjacencyOnCubeHasTheThreeCoordinateNeighbors() {
    Bundle input = ExampleShapes.Cube().Add("vertex_count", 8);
    Bundle output = GspCase.Call("example.vertex_adjacency", "unit_cube", input);
    int[][] expected = {
      new[] { 1, 3, 4 }, new[] { 0, 2, 5 }, new[] { 1, 3, 6 }, new[] { 0, 2, 7 },
      new[] { 0, 5, 7 }, new[] { 1, 4, 6 }, new[] { 2, 5, 7 }, new[] { 3, 4, 6 }
    };
    int[][] actual = output.GetRaggedInts("adjacency");
    Assert.Equal(expected.Length, actual.Length);
    for (int vertex = 0; vertex < expected.Length; vertex++) {
      Assert.Equal(expected[vertex], actual[vertex]);
    }
  }

  [Fact]
  public void VertexAdjacencyDoesNotAddASelfEdgeForATriangleStoredAsAQuad() {
    Bundle input = new Bundle()
        .Add("F", new[] { 0, 1, 2, 2 }, 1, 4)
        .Add("vertex_count", 3);
    Bundle output = GspCase.Call("example.vertex_adjacency", "triangle_in_quad", input);
    int[][] actual = output.GetRaggedInts("adjacency");
    Assert.Equal(new[] { 1, 2 }, actual[0]);
    Assert.Equal(new[] { 0, 2 }, actual[1]);
    Assert.Equal(new[] { 0, 1 }, actual[2]);
  }

  [Fact]
  public void TransformPointsAppliesTranslation() {
    double[] matrix = {
      1, 0, 0, 5,
      0, 1, 0, -3,
      0, 0, 1, 2,
      0, 0, 0, 1
    };
    Bundle input = ExampleShapes.TransformInput(
        new double[] { 1, 2, 3, -1, 0, 2 }, 2, matrix);
    Bundle output = GspCase.Call("example.transform_points", "translation", input);
    AssertValues(new double[] { 6, -1, 5, 4, -3, 4 }, output.GetDoubles("P", 3));
  }

  [Fact]
  public void TransformPointsRotatesNinetyDegreesAroundZ() {
    double[] matrix = {
      0, -1, 0, 0,
      1, 0, 0, 0,
      0, 0, 1, 0,
      0, 0, 0, 1
    };
    Bundle input = ExampleShapes.TransformInput(
        new double[] { 1, 0, 2, 0, 1, -1 }, 2, matrix);
    Bundle output = GspCase.Call("example.transform_points", "rotation_z_90", input);
    AssertValues(new double[] { 0, 1, 2, -1, 0, -1 }, output.GetDoubles("P", 3));
  }

  [Fact]
  public void TransformPointsAcceptsAnEmptyPointArray() {
    double[] identity = {
      1, 0, 0, 0,
      0, 1, 0, 0,
      0, 0, 1, 0,
      0, 0, 0, 1
    };
    Bundle input = ExampleShapes.TransformInput(Array.Empty<double>(), 0, identity);
    Bundle output = GspCase.Call("example.transform_points", "empty_points", input);
    Assert.Empty(output.GetDoubles("P", 3));
    Assert.Equal(0, output.Rows("P"));
  }

  [Fact]
  public void TransformPointsRejectsANonAffineMatrix() {
    double[] matrix = {
      1, 0, 0, 0,
      0, 1, 0, 0,
      0, 0, 1, 0,
      0, 0, 0, 0
    };
    Bundle input = ExampleShapes.TransformInput(new double[] { 1, 2, 3 }, 1, matrix);
    GspCase.CallExpectError(
        "example.transform_points", "non_affine", input,
        "M is not an affine transformation: its last row must be (0, 0, 0, 1)");
  }

  [Fact]
  public void MeshSummaryReportsAClosedCubeAndItsLabel() {
    Bundle output = GspCase.Call("example.mesh_summary", "closed_cube", ExampleShapes.Cube());
    Assert.Equal("mesh: 8 vertices, 6 faces", output.GetString("summary"));
    Assert.True(output.GetBool("is_closed"));

    Bundle labeled = ExampleShapes.Cube().Add("label", "solid");
    Bundle labeledOutput = GspCase.Call("example.mesh_summary", "custom_label", labeled);
    Assert.Equal("solid: 8 vertices, 6 faces", labeledOutput.GetString("summary"));
    Assert.True(labeledOutput.GetBool("is_closed"));
  }

  [Fact]
  public void MeshSummaryReportsAnOpenGrid() {
    Bundle grid = new Bundle()
        .Add("V", new double[] { 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0 }, 4, 3)
        .Add("F", new[] { 0, 1, 2, 3 }, 1, 4);
    Bundle output = GspCase.Call("example.mesh_summary", "open_grid", grid);
    Assert.Equal("mesh: 4 vertices, 1 faces", output.GetString("summary"));
    Assert.False(output.GetBool("is_closed"));
  }

  private static void AssertValues(double[] expected, double[] actual) {
    Assert.Equal(expected.Length, actual.Length);
    for (int i = 0; i < expected.Length; i++) {
      Assert.Equal(expected[i], actual[i], 12);
    }
  }
}
