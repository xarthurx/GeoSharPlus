#nullable enable

using System;
using System.Linq;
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
        "has the index 8", GspStatus.BadInput);
  }

  [Fact]
  public void MeshCentroidRejectsFiveFaceColumns() {
    Bundle input = new Bundle()
        .Add("V", ExampleShapes.Vertices(), 8, 3)
        .Add("F", new int[] { 0, 1, 2, 3, 4 }, 1, 5);
    GspCase.CallExpectError(
        "example.mesh_centroid", "five_face_columns", input,
        "must have 3 or 4 columns", GspStatus.BadInput);
  }

  [Fact]
  public void MeshCentroidRejectsMeshWithoutFaces() {
    Bundle input = new Bundle()
        .Add("V", ExampleShapes.Vertices(), 8, 3)
        .Add("F", Array.Empty<int>(), 0, 3);
    GspCase.CallExpectError(
        "example.mesh_centroid", "no_faces", input, "the mesh has no faces",
        GspStatus.FunctionError);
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
  public void VertexNormalsWarnAndUseNaNForAnUnreferencedVertex() {
    Bundle input = new Bundle()
        .Add("V", new double[] { 0, 0, 0, 1, 0, 0, 0, 1, 0, 2, 2, 2 }, 4, 3)
        .Add("F", new[] { 0, 1, 2 }, 1, 3);
    Bundle output = GspCase.Call("example.vertex_normals", "unreferenced_vertex", input);

    Assert.Equal(
        new[] { "3 N values are undefined at 1 vertex because its incident face-normal sum is zero." },
        output.Warnings);
    double[] normals = output.GetDoubles("N", 3);
    AssertValues(new double[] { 0, 0, 1, 0, 0, 1, 0, 0, 1 }, normals[..9]);
    Assert.All(normals[9..], value => Assert.True(double.IsNaN(value)));
  }

  [Fact]
  public void VertexAdjacencyOnCubeHasTheThreeCoordinateNeighbors() {
    Bundle input = ExampleShapes.Cube();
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
        .Add("V", new double[] { 0, 0, 0, 1, 0, 0, 0, 1, 0 }, 3, 3)
        .Add("F", new[] { 0, 1, 2, 2 }, 1, 4);
    Bundle output = GspCase.Call("example.vertex_adjacency", "triangle_in_quad", input);
    int[][] actual = output.GetRaggedInts("adjacency");
    Assert.Equal(new[] { 1, 2 }, actual[0]);
    Assert.Equal(new[] { 0, 2 }, actual[1]);
    Assert.Equal(new[] { 0, 1 }, actual[2]);
  }

  [Fact]
  public void VertexAdjacencyWarnsForAnUnreferencedVertex() {
    Bundle input = new Bundle()
        .Add("V", new double[] { 0, 0, 0, 1, 0, 0, 0, 1, 0, 2, 2, 2 }, 4, 3)
        .Add("F", new[] { 0, 1, 2 }, 1, 3);
    Bundle output = GspCase.Call("example.vertex_adjacency", "unreferenced_vertex", input);

    Assert.Equal(
        new[] { "1 vertex has no incident face; its adjacency list is empty." },
        output.Warnings);
    int[][] actual = output.GetRaggedInts("adjacency");
    Assert.Equal(4, actual.Length);
    Assert.Empty(actual[3]);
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
        "M is not an affine transformation: its last row must be (0, 0, 0, 1)",
        GspStatus.FunctionError);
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

  [Fact]
  public void SmoothScalarKeepsAConstantFieldOnAnOctahedron() {
    Bundle input = ExampleShapes.Octahedron().Add("S", new[] { 7.0, 7.0, 7.0, 7.0, 7.0, 7.0 });
    Bundle output = GspCase.Call("example.smooth_scalar", "constant_field", input);
    AssertValues(new[] { 7.0, 7.0, 7.0, 7.0, 7.0, 7.0 }, output.GetDoubles("S", 1));

    double[] maxValues = Enumerable.Repeat(double.MaxValue, 6).ToArray();
    Bundle maxInput = ExampleShapes.Octahedron().Add("S", maxValues);
    Bundle maxOutput = GspCase.Call("example.smooth_scalar", "max_finite_constant", maxInput);
    Assert.Equal(maxValues, maxOutput.GetDoubles("S", 1));
  }

  [Fact]
  public void SmoothScalarTurnsTheOctahedronXFieldIntoZero() {
    Bundle input = ExampleShapes.Octahedron().Add("S", new[] { 1.0, -1.0, 0.0, 0.0, 0.0, 0.0 });
    Bundle output = GspCase.Call("example.smooth_scalar", "octahedron_x_field", input);
    AssertValues(new[] { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 }, output.GetDoubles("S", 1));
  }

  [Fact]
  public void SmoothScalarWithZeroIterationsReturnsItsInput() {
    double[] values = { 1.0, -1.0, 0.0, 0.0, 0.0, 0.0 };
    Bundle input = ExampleShapes.Octahedron().Add("S", values).Add("iterations", 0);
    Bundle output = GspCase.Call("example.smooth_scalar", "zero_iterations", input);
    AssertValues(values, output.GetDoubles("S", 1));
  }

  [Theory]
  [InlineData(-1, "negative_iterations")]
  [InlineData(1001, "too_many_iterations")]
  public void SmoothScalarRejectsIterationsOutsideItsRange(int iterations, string caseName) {
    Bundle input = ExampleShapes.Octahedron()
        .Add("S", new[] { 1.0, -1.0, 0.0, 0.0, 0.0, 0.0 })
        .Add("iterations", iterations);
    GspCase.CallExpectError(
        "example.smooth_scalar", caseName, input, "iterations must be from 0 to 1000",
        GspStatus.BadInput);
  }

  [Fact]
  public void SamplePointsLieOnTheirTrianglesAndRepeatForTheSameSeed() {
    Bundle input = ExampleShapes.Cube(triangles: true).Add("count", 40).Add("seed", 42L);
    Bundle output = GspCase.Call("example.sample_points", "seed_42", input);
    Bundle repeated = GspCase.Call("example.sample_points", "seed_42", input);
    AssertSamplesInTriangles(input, output);
    Assert.Equal(output.GetDoubles("P", 3), repeated.GetDoubles("P", 3));
    Assert.Equal(output.GetInts("face", 1), repeated.GetInts("face", 1));
  }

  [Fact]
  public void SamplePointsChangeForADifferentSeed() {
    Bundle firstInput = ExampleShapes.Cube(triangles: true).Add("count", 40).Add("seed", 42L);
    Bundle secondInput = ExampleShapes.Cube(triangles: true).Add("count", 40).Add("seed", 43L);
    Bundle first = GspCase.Call("example.sample_points", "seed_42", firstInput);
    Bundle second = GspCase.Call("example.sample_points", "seed_43", secondInput);
    Assert.False(first.GetDoubles("P", 3).SequenceEqual(second.GetDoubles("P", 3)));
  }

  [Fact]
  public void SamplePointsWithZeroCountReturnsEmptyArrays() {
    Bundle input = new Bundle()
        .Add("V", new double[] { 0, 0, 0, 1e308, 0, 0, 0, 1e308, 0 }, 3, 3)
        .Add("F", new[] { 0, 1, 2 }, 1, 3)
        .Add("count", 0)
        .Add("seed", 17L);
    Bundle output = GspCase.Call("example.sample_points", "zero_count", input);
    Assert.Empty(output.GetDoubles("P", 3));
    Assert.Empty(output.GetInts("face", 1));
    Assert.Equal(0, output.Rows("P"));
    Assert.Equal(0, output.Rows("face"));
  }

  [Theory]
  [InlineData(-1, "negative_count")]
  [InlineData(1000001, "too_many_points")]
  public void SamplePointsRejectsCountOutsideItsRange(int count, string caseName) {
    Bundle input = ExampleShapes.Cube(triangles: true).Add("count", count).Add("seed", 17L);
    GspCase.CallExpectError(
        "example.sample_points", caseName, input, "count must be from 0 to 1000000",
        GspStatus.BadInput);
  }

  [Fact]
  public void SamplePointsRejectsPositiveCountOnAZeroAreaMesh() {
    Bundle input = new Bundle()
        .Add("V", new double[] { 0, 0, 0, 1, 0, 0, 2, 0, 0 }, 3, 3)
        .Add("F", new[] { 0, 1, 2 }, 1, 3)
        .Add("count", 1)
        .Add("seed", 17L);
    GspCase.CallExpectError(
        "example.sample_points", "zero_area", input, "the mesh surface area is 0",
        GspStatus.FunctionError);
  }

  [Fact]
  public void SamplePointsReportsTheFaceWithNonfiniteArea() {
    Bundle input = new Bundle()
        .Add("V", new double[] { 0, 0, 0, 1e308, 0, 0, 0, 1e308, 0 }, 3, 3)
        .Add("F", new[] { 0, 1, 2 }, 1, 3)
        .Add("count", 1)
        .Add("seed", 17L);
    GspCase.CallExpectError(
        "example.sample_points", "nonfinite_face_area", input,
        "face 0 has a nonfinite area inf", GspStatus.FunctionError);
  }

  [Fact]
  public void SamplePointsReportsTheFaceThatMakesTotalAreaNonfinite() {
    Bundle input = new Bundle()
        .Add("V", new double[] { 0, 0, 0, 1e154, 0, 0, 0, 1e154, 0 }, 3, 3)
        .Add("F", new[] { 0, 1, 2, 0, 1, 2, 0, 1, 2, 0, 1, 2 }, 4, 3)
        .Add("count", 1)
        .Add("seed", 17L);
    GspException error = GspCase.CallExpectError(
        "example.sample_points", "nonfinite_total_area", input,
        "total mesh area became nonfinite at face 3", GspStatus.FunctionError);
    Assert.Contains("with area", error.Message);
    Assert.Contains("total is inf", error.Message);
  }

  private static void AssertSamplesInTriangles(Bundle input, Bundle output) {
    double[] vertices = input.GetDoubles("V", 3);
    int[] faces = input.GetInts("F", 3);
    double[] points = output.GetDoubles("P", 3);
    int[] sampledFaces = output.GetInts("face", 1);
    int count = input.GetInt("count");
    Assert.Equal(count, points.Length / 3);
    Assert.Equal(count, sampledFaces.Length);
    for (int sample = 0; sample < sampledFaces.Length; sample++) {
      int face = sampledFaces[sample];
      Assert.InRange(face, 0, faces.Length / 3 - 1);
      int a = faces[3 * face];
      int b = faces[3 * face + 1];
      int c = faces[3 * face + 2];
      double abx = vertices[3 * b] - vertices[3 * a];
      double aby = vertices[3 * b + 1] - vertices[3 * a + 1];
      double abz = vertices[3 * b + 2] - vertices[3 * a + 2];
      double acx = vertices[3 * c] - vertices[3 * a];
      double acy = vertices[3 * c + 1] - vertices[3 * a + 1];
      double acz = vertices[3 * c + 2] - vertices[3 * a + 2];
      double apx = points[3 * sample] - vertices[3 * a];
      double apy = points[3 * sample + 1] - vertices[3 * a + 1];
      double apz = points[3 * sample + 2] - vertices[3 * a + 2];
      double d00 = abx * abx + aby * aby + abz * abz;
      double d01 = abx * acx + aby * acy + abz * acz;
      double d11 = acx * acx + acy * acy + acz * acz;
      double d20 = apx * abx + apy * aby + apz * abz;
      double d21 = apx * acx + apy * acy + apz * acz;
      double denominator = d00 * d11 - d01 * d01;
      Assert.True(denominator > 0.0);
      double weightB = (d11 * d20 - d01 * d21) / denominator;
      double weightC = (d00 * d21 - d01 * d20) / denominator;
      double weightA = 1.0 - weightB - weightC;
      Assert.InRange(weightA, -1e-12, 1.0 + 1e-12);
      Assert.InRange(weightB, -1e-12, 1.0 + 1e-12);
      Assert.InRange(weightC, -1e-12, 1.0 + 1e-12);
      Assert.InRange(Math.Abs(weightA + weightB + weightC - 1.0), 0.0, 1e-12);
      double reconstructedX = weightA * vertices[3 * a] + weightB * vertices[3 * b] +
                              weightC * vertices[3 * c];
      double reconstructedY = weightA * vertices[3 * a + 1] + weightB * vertices[3 * b + 1] +
                              weightC * vertices[3 * c + 1];
      double reconstructedZ = weightA * vertices[3 * a + 2] + weightB * vertices[3 * b + 2] +
                              weightC * vertices[3 * c + 2];
      Assert.InRange(Math.Abs(points[3 * sample] - reconstructedX), 0.0, 1e-12);
      Assert.InRange(Math.Abs(points[3 * sample + 1] - reconstructedY), 0.0, 1e-12);
      Assert.InRange(Math.Abs(points[3 * sample + 2] - reconstructedZ), 0.0, 1e-12);
    }
  }

  private static void AssertValues(double[] expected, double[] actual) {
    Assert.Equal(expected.Length, actual.Length);
    for (int i = 0; i < expected.Length; i++) {
      Assert.Equal(expected[i], actual[i], 12);
    }
  }
}
