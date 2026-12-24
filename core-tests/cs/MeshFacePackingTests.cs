#nullable enable

using System;
using Gsp;
using Xunit;

namespace Gsp.CoreTests;

public class MeshFacePackingTests {
  [Fact]
  public void PackQuadMeshKeepsFourFaceIndices() {
    int[] packed = MeshFacePacking.PackFaces(
        new[] { new MeshFaceIndices(0, 1, 2, 3) }, static face => face, MeshFaces.Quads, out int columns);

    Assert.Equal(4, columns);
    Assert.Equal(new[] { 0, 1, 2, 3 }, packed);
  }

  [Fact]
  public void PackTriangleMeshPadsEachFaceForQuads() {
    int[] packed = MeshFacePacking.PackFaces(
        new[] { new MeshFaceIndices(0, 1, 2) }, static face => face, MeshFaces.Quads, out int columns);

    Assert.Equal(4, columns);
    Assert.Equal(new[] { 0, 1, 2, 2 }, packed);
  }

  [Fact]
  public void PackMixedMeshKeepsQuadsAndPadsTriangles() {
    int[] packed = MeshFacePacking.PackFaces(
        new[] { new MeshFaceIndices(0, 1, 2), new MeshFaceIndices(2, 3, 4, 5) },
        static face => face,
        MeshFaces.Quads,
        out int columns);

    Assert.Equal(4, columns);
    Assert.Equal(new[] { 0, 1, 2, 2, 2, 3, 4, 5 }, packed);
  }

  [Fact]
  public void PackFacesRejectsQuadsWhenTrianglesAreRequested() {
    var error = Assert.Throws<ArgumentException>(() => MeshFacePacking.PackFaces(
        new[] { new MeshFaceIndices(0, 1, 2, 3) },
        static face => face,
        MeshFaces.Triangles,
        out _));

    Assert.Contains("caller must give triangles", error.Message);
  }

  [Fact]
  public void PackQuadRowsRejectsQuadsWhenTrianglesAreRequested() {
    var error = Assert.Throws<ArgumentException>(() => MeshFacePacking.PackQuadRows(
        new[] { 0, 1, 2, 3 }, MeshFaces.Triangles, out _));

    Assert.Contains("caller must give triangles", error.Message);
  }

  // PackQuadRows gets the faces as Rhino gives them in one call. It must give the same
  // result as PackFaces for each mode.
  // The parameter is an int: a public test method cannot have the internal type MeshFaces.
  [Theory]
  [InlineData((int)MeshFaces.Auto)]
  [InlineData((int)MeshFaces.Triangles)]
  [InlineData((int)MeshFaces.Quads)]
  public void PackQuadRowsAgreesWithPackFaces(int modeValue) {
    var mode = (MeshFaces)modeValue;
    MeshFaceIndices[][] meshes = {
      new[] { new MeshFaceIndices(0, 1, 2), new MeshFaceIndices(2, 1, 3) },
      new[] { new MeshFaceIndices(0, 1, 2, 3), new MeshFaceIndices(1, 4, 5, 2) },
      new[] { new MeshFaceIndices(0, 1, 2), new MeshFaceIndices(2, 3, 4, 5) },
      Array.Empty<MeshFaceIndices>(),
    };
    foreach (MeshFaceIndices[] faces in meshes) {
      if (mode == MeshFaces.Triangles && Array.Exists(faces, static face => face.C != face.D)) {
        continue;
      }
      int[] expected = MeshFacePacking.PackFaces(faces, static face => face, mode, out int expectedColumns);
      var rows = new int[4 * faces.Length];
      for (int i = 0; i < faces.Length; i++) {
        rows[4 * i] = faces[i].A;
        rows[4 * i + 1] = faces[i].B;
        rows[4 * i + 2] = faces[i].C;
        rows[4 * i + 3] = faces[i].D;
      }
      int[] actual = MeshFacePacking.PackQuadRows(rows, mode, out int actualColumns);
      Assert.Equal(expectedColumns, actualColumns);
      Assert.Equal(expected, actual);
    }
  }

  [Fact]
  public void PackQuadRowsRejectsAnArrayThatIsNotFourValuesForEachFace() {
    Assert.Throws<ArgumentException>(
        () => MeshFacePacking.PackQuadRows(new[] { 0, 1, 2 }, MeshFaces.Auto, out _));
  }

  [Fact]
  public void PackEmptyMeshKeepsFourFaceColumns() {
    int[] packed = MeshFacePacking.PackFaces(
        Array.Empty<MeshFaceIndices>(), static face => face, MeshFaces.Quads, out int columns);

    Assert.Equal(4, columns);
    Assert.Empty(packed);
  }

  [Fact]
  public void ReplaceTiedQuadRowsSelectsACOnlyForTheBDRows() {
    int[] inputFaces = { 0, 1, 2, 3 };
    double[] vertices = {
      0, 0, 0,
      1, 0, 0,
      1, 1, 0,
      0, 1, 0,
    };
    int[] bdRows = { 0, 1, 3, 3, 1, 2, 3, 3 };
    MeshFacePacking.ReplaceTiedQuadRows(inputFaces, bdRows, vertices, true);
    Assert.Equal(new[] { 0, 1, 2, 2, 0, 2, 3, 3 }, bdRows);

    int[] acRows = { 0, 1, 2, 2, 0, 2, 3, 3 };
    MeshFacePacking.ReplaceTiedQuadRows(inputFaces, acRows, vertices, true);
    Assert.Equal(new[] { 0, 1, 2, 2, 0, 2, 3, 3 }, acRows);
  }

  [Fact]
  public void DiagonalsUseTheRelativeToleranceForDoubleVertices() {
    Assert.True(MeshFacePacking.DiagonalsAreEqual(
        RelativeDifferenceQuad(5e-7), 0, 1, 2, 3, true));
    Assert.False(MeshFacePacking.DiagonalsAreEqual(
        RelativeDifferenceQuad(2e-6), 0, 1, 2, 3, true));
  }

  [Fact]
  public void DiagonalsUseVertexPrecisionAtLargeCoordinates() {
    double[] vertices = {
      2000, 2000, 0,
      2000.07, 1999.93, 0,
      2000.14, 2000, 0,
      2000.07, 2000.07014, 0,
    };

    Assert.True(MeshFacePacking.DiagonalsAreEqual(vertices, 0, 1, 2, 3, false));
    Assert.False(MeshFacePacking.DiagonalsAreEqual(vertices, 0, 1, 2, 3, true));
  }

  [Fact]
  public void ReplaceTiedQuadRowsKeepsZeroLengthAndSingleTriangleRows() {
    int[] inputQuad = { 0, 1, 2, 3 };
    double[] coincident = { 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4 };
    Assert.False(MeshFacePacking.DiagonalsAreEqual(coincident, 0, 1, 2, 3, true));

    int[] oneRow = { 0, 1, 3, 3 };
    double[] vertices = { 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0 };
    MeshFacePacking.ReplaceTiedQuadRows(inputQuad, oneRow, vertices, true);
    Assert.Equal(new[] { 0, 1, 3, 3 }, oneRow);

    int[] triangleFace = { 0, 1, 2, 2 };
    int[] triangleRows = { 0, 1, 2, 2 };
    MeshFacePacking.ReplaceTiedQuadRows(triangleFace, triangleRows, vertices, true);
    Assert.Equal(new[] { 0, 1, 2, 2 }, triangleRows);
  }

  [Fact]
  public void MapTriangleRowsToSourceFacesMapsMixedInputFaces() {
    int[] inputFaces = {
      0, 1, 2, 2,
      0, 1, 2, 3,
      3, 4, 5, 5,
    };
    int[] triangleRows = {
      0, 1, 2, 2,
      0, 1, 3, 3,
      3, 4, 5, 5,
      1, 2, 3, 3,
    };

    Assert.Equal(
        new[] { 0, 1, 2, 1 },
        MeshFacePacking.MapTriangleRowsToSourceFaces(inputFaces, triangleRows));
  }

  [Fact]
  public void MapTriangleRowsToSourceFacesRejectsAnAppendedRowWithoutAQuad() {
    int[] inputFaces = { 0, 1, 2, 2 };
    int[] triangleRows = { 0, 1, 2, 2, 3, 4, 5, 5 };

    Assert.Throws<ArgumentException>(
        () => MeshFacePacking.MapTriangleRowsToSourceFaces(inputFaces, triangleRows));
  }

  [Fact]
  public void ADiagonalOfLengthZeroIsNotATie() {
    // The points a and c are at the same location, and b-d is shorter than the precision
    // bound of the coordinates. Rhino uses b-d for this quad, so the rule must not select a-c.
    double[] vertices = {
      1000, 0, 0,
      1000, 1e-13, 0,
      1000, 0, 0,
      1000, -1e-13, 0,
    };

    Assert.False(MeshFacePacking.DiagonalsAreEqual(vertices, 0, 1, 2, 3, true));
    Assert.False(MeshFacePacking.DiagonalsAreEqual(vertices, 1, 0, 3, 2, true));
  }

  [Fact]
  public void ReplaceTiedQuadRowsChangesOnlyTheTiedQuadsOfAMixedMesh() {
    // Face 0: a square with Rhino's b-d rows. Face 1: a triangle. Face 2: a quad with the
    // points d and a at the same location; Rhino keeps it as the one triangle (a, b, c).
    // Face 3: a quad with a shorter b-d diagonal. Face 4: a square with the a-c rows.
    double[] vertices = {
      0, 0, 0,
      1, 0, 0,
      1, 1, 0,
      0, 1, 0,
      2, 0, 0,
      2, 1, 0,
      3, 0, 0,
      3.5, 1.5, 0,
      4, 0, 0,
      5, 0, 0,
      5, 1, 0,
      4, 1, 0,
      6, 0, 0,
      7, 0, 0,
      7, 1, 0,
      6, 0, 0,
    };
    int[] inputFaces = {
      0, 1, 2, 3,
      1, 4, 5, 5,
      12, 13, 14, 15,
      4, 6, 7, 5,
      8, 9, 10, 11,
    };
    int[] rows = {
      0, 1, 3, 3,
      1, 4, 5, 5,
      12, 13, 14, 14,
      4, 6, 5, 5,
      8, 9, 10, 10,
      1, 2, 3, 3,
      6, 7, 5, 5,
      8, 10, 11, 11,
    };

    Assert.Equal(
        new[] { 0, 1, 2, 3, 4, 0, 3, 4 },
        MeshFacePacking.MapTriangleRowsToSourceFaces(inputFaces, rows));

    MeshFacePacking.ReplaceTiedQuadRows(inputFaces, rows, vertices, true);
    Assert.Equal(
        new[] {
          0, 1, 2, 2,
          1, 4, 5, 5,
          12, 13, 14, 14,
          4, 6, 5, 5,
          8, 9, 10, 10,
          0, 2, 3, 3,
          6, 7, 5, 5,
          8, 10, 11, 11,
        },
        rows);
  }

  [Fact]
  public void MapTriangleRowsToSourceFacesUsesTheRowPatternsOfRhino() {
    // Rhino 8.38 gave these rows. Face 0 has two points at the same location and stays one
    // triangle. Face 1 shares three vertices with face 0. A test of the vertex sets only
    // (core 2.2.0) gave the appended row to face 0.
    int[] inputFaces = {
      0, 1, 4, 2,
      3, 2, 1, 4,
    };
    int[] triangleRows = {
      0, 1, 4, 4,
      3, 2, 4, 4,
      2, 1, 4, 4,
    };

    Assert.Equal(
        new[] { 0, 1, 1 },
        MeshFacePacking.MapTriangleRowsToSourceFaces(inputFaces, triangleRows));
  }

  private static double[] RelativeDifferenceQuad(double difference) => new[] {
    0.0, 0.0, 0.0,
    0.5, -0.5, 0.0,
    1.0, 0.0, 0.0,
    0.5, 0.5 + difference, 0.0,
  };
}
