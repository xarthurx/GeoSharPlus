#nullable enable

using System;
using System.Collections.Generic;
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

  [Fact]
  public void CompleteTriangleRowsMatchesTheUnconvertedQuadTable() {
    int[][] rowsByCase = {
      new[] { 0, 1, 2, 2, 4, 6, 7, 7, 8, 9, 11, 11, 0, 2, 3, 3, 9, 10, 11, 11 },
      new[] { 0, 1, 2, 2, 5, 7, 4, 4, 8, 9, 11, 11, 0, 2, 3, 3, 9, 10, 11, 11 },
      new[] { 0, 1, 2, 2, 4, 5, 6, 6, 8, 9, 11, 11, 0, 2, 3, 3, 9, 10, 11, 11 },
      new[] { 0, 1, 2, 2, 4, 5, 4, 4, 8, 9, 11, 11, 0, 2, 3, 3, 4, 4, 7, 7, 9, 10, 11, 11 },
      new[] { 0, 1, 2, 2, 4, 5, 5, 5, 8, 9, 11, 11, 0, 2, 3, 3, 5, 6, 5, 5, 9, 10, 11, 11 },
      new[] { 0, 1, 2, 2, 4, 4, 4, 4, 8, 9, 11, 11, 0, 2, 3, 3, 4, 4, 7, 7, 9, 10, 11, 11 },
      new[] { 0, 1, 2, 2, 4, 5, 5, 5, 8, 9, 11, 11, 0, 2, 3, 3, 4, 5, 4, 4, 9, 10, 11, 11 },
      new[] { 0, 1, 2, 2, 4, 5, 4, 4, 8, 9, 11, 11, 0, 2, 3, 3, 4, 4, 5, 5, 9, 10, 11, 11 },
      new[] { 0, 1, 2, 2, 4, 5, 6, 6, 8, 9, 11, 11, 0, 2, 3, 3, 4, 6, 7, 7, 9, 10, 11, 11 },
      new[] { 0, 1, 2, 2, 4, 5, 6, 6, 8, 9, 11, 11, 0, 2, 3, 3, 4, 6, 7, 7, 9, 10, 11, 11 },
    };
    int[][] sourcesByCase = {
      new[] { 0, 1, 2, 0, 2 },
      new[] { 0, 1, 2, 0, 2 },
      new[] { 0, 1, 2, 0, 2 },
      new[] { 0, 1, 2, 0, 1, 2 },
      new[] { 0, 1, 2, 0, 1, 2 },
      new[] { 0, 1, 2, 0, 1, 2 },
      new[] { 0, 1, 2, 0, 1, 2 },
      new[] { 0, 1, 2, 0, 1, 2 },
      new[] { 0, 1, 2, 0, 1, 2 },
      new[] { 0, 1, 2, 0, 1, 2 },
    };
    int[][] testedFaces = {
      new[] { 4, 4, 6, 7 },
      new[] { 4, 5, 5, 7 },
      new[] { 4, 5, 6, 4 },
      new[] { 4, 5, 4, 7 },
      new[] { 4, 5, 6, 5 },
      new[] { 4, 4, 4, 7 },
      new[] { 4, 5, 5, 4 },
      new[] { 4, 5, 4, 5 },
      new[] { 4, 5, 6, 7 },
      new[] { 4, 5, 6, 7 },
    };

    for (int test = 0; test < testedFaces.Length; test++) {
      int[] inputFaces = ThreeFaceInput(testedFaces[test]);
      int[] convertedRows = ThreeFaceConvertedRows(testedFaces[test]);
      TriangleFaceRows actual = MeshFacePacking.CompleteTriangleRows(inputFaces, convertedRows);
      Assert.Equal(rowsByCase[test], actual.Rows);
      Assert.Equal(sourcesByCase[test], actual.SourceFaces);
      int oneRowCount = test < 3 ? 1 : 0;
      int twoRowCount = test < 3 ? 0 : 1;
      Assert.Equal(new UnconvertedQuadCounts(oneRowCount, twoRowCount), actual.UnconvertedQuads);
    }
  }

  [Fact]
  public void UnconvertedQuadRowsFollowBothRulesForEveryRepeatedIndexPattern() {
    for (int a = 0; a < 4; a++) {
      for (int b = 0; b < 4; b++) {
        for (int c = 0; c < 4; c++) {
          for (int d = 0; d < 4; d++) {
            if (c == d) {
              continue;
            }
            int[] corners = { a, b, c, d };
            if (new HashSet<int>(corners).Count == 4) {
              continue;
            }

            bool oneRowRule = new HashSet<int>(corners).Count == 3 &&
                              (a == b || b == c || d == a);
            TriangleFaceRows actual = MeshFacePacking.CompleteTriangleRows(corners, corners);
            if (oneRowRule) {
              Assert.Equal(1, actual.Rows.Length / 4);
              Assert.Equal(3, DistinctCount(actual.Rows, 0));
              Assert.Equal(new UnconvertedQuadCounts(1, 0), actual.UnconvertedQuads);
              continue;
            }

            Assert.Equal(2, actual.Rows.Length / 4);
            Assert.Equal(new UnconvertedQuadCounts(0, 1), actual.UnconvertedQuads);
            Assert.True(DistinctCount(actual.Rows, 0) < 3, $"first row for ({a},{b},{c},{d})");
            Assert.True(DistinctCount(actual.Rows, 4) < 3, $"second row for ({a},{b},{c},{d})");
          }
        }
      }
    }
  }

  [Fact]
  public void UnconvertedQuadWarningFormatsEachCountPattern() {
    Assert.Equal(
        "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has three different vertices and is used as one triangle.",
        MeshFacePacking.FormatUnconvertedQuadWarning(new UnconvertedQuadCounts(1, 0)));
    Assert.Equal(
        "Rhino cannot split 2 quad faces of the mesh into triangles: each face has a repeated vertex, or its opposite corners are at the same place. 2 faces have three different vertices, and each is used as one triangle.",
        MeshFacePacking.FormatUnconvertedQuadWarning(new UnconvertedQuadCounts(2, 0)));
    Assert.Equal(
        "Rhino cannot split 1 quad face of the mesh into triangles: the face has a repeated vertex, or its opposite corners are at the same place. 1 face has no area, and its triangles have no area.",
        MeshFacePacking.FormatUnconvertedQuadWarning(new UnconvertedQuadCounts(0, 1)));
    Assert.Equal(
        "Rhino cannot split 2 quad faces of the mesh into triangles: each face has a repeated vertex, or its opposite corners are at the same place. 2 faces have no area, and their triangles have no area.",
        MeshFacePacking.FormatUnconvertedQuadWarning(new UnconvertedQuadCounts(0, 2)));
    Assert.Equal(
        "Rhino cannot split 3 quad faces of the mesh into triangles: each face has a repeated vertex, or its opposite corners are at the same place. 2 faces have three different vertices, and each is used as one triangle. 1 face has no area, and its triangles have no area.",
        MeshFacePacking.FormatUnconvertedQuadWarning(new UnconvertedQuadCounts(2, 1)));
  }

  // The Rhino adapter does not call CompleteTriangleRows for rows without a quad row. This
  // test shows that the call changes nothing for such rows.
  [Fact]
  public void CompleteTriangleRowsKeepsRhinosRowsWithoutAnUnconvertedQuad() {
    // Face 0: a quad that Rhino split along a-c. Face 1: a triangle. Face 2: a quad that
    // Rhino converted to one triangle. Face 3: a quad that Rhino split along b-d.
    int[] inputFaces = {
      0, 1, 2, 3,
      4, 5, 6, 6,
      7, 8, 9, 10,
      11, 12, 13, 14,
    };
    int[] convertedRows = {
      0, 1, 2, 2,
      4, 5, 6, 6,
      8, 9, 10, 10,
      11, 12, 14, 14,
      0, 2, 3, 3,
      12, 13, 14, 14,
    };
    Assert.False(MeshFacePacking.HasQuadRows(convertedRows));

    TriangleFaceRows completed = MeshFacePacking.CompleteTriangleRows(inputFaces, convertedRows);

    Assert.Equal(convertedRows, completed.Rows);
    Assert.Equal(
        MeshFacePacking.MapTriangleRowsToSourceFaces(inputFaces, convertedRows),
        completed.SourceFaces);
    Assert.Equal(new[] { 0, 1, 2, 3, 0, 3 }, completed.SourceFaces);
    Assert.Equal(new UnconvertedQuadCounts(0, 0), completed.UnconvertedQuads);
  }

  [Fact]
  public void CompleteTriangleRowsOrdersTwoUnconvertedQuadsBetweenRhinoSplits() {
    int[] inputFaces = {
      0, 1, 2, 3,
      4, 5, 4, 7,
      8, 8, 10, 11,
      12, 13, 14, 15,
      16, 17, 18, 19,
    };
    int[] convertedRows = {
      0, 1, 2, 2,
      4, 5, 4, 7,
      8, 8, 10, 11,
      12, 13, 14, 15,
      16, 17, 19, 19,
      0, 2, 3, 3,
      17, 18, 19, 19,
    };

    TriangleFaceRows actual = MeshFacePacking.CompleteTriangleRows(inputFaces, convertedRows);

    Assert.Equal(
        new[] {
          0, 1, 2, 2, 4, 5, 4, 4, 8, 10, 11, 11, 12, 13, 14, 14, 16, 17, 19, 19,
          0, 2, 3, 3, 4, 4, 7, 7, 12, 14, 15, 15, 17, 18, 19, 19,
        },
        actual.Rows);
    Assert.Equal(new[] { 0, 1, 2, 3, 4, 0, 1, 3, 4 }, actual.SourceFaces);
  }

  [Fact]
  public void CompleteTriangleRowsSplitsAnUnconvertedQuadWithNoOtherFaces() {
    int[] inputFaces = { 4, 4, 6, 7 };
    int[] convertedRows = { 4, 4, 6, 7 };

    TriangleFaceRows actual = MeshFacePacking.CompleteTriangleRows(inputFaces, convertedRows);

    Assert.Equal(new[] { 4, 6, 7, 7 }, actual.Rows);
    Assert.Equal(new[] { 0 }, actual.SourceFaces);
  }

  [Fact]
  public void CompleteTriangleRowsKeepsRhinosSingleTriangleBeforeUnconvertedQuad() {
    int[] inputFaces = {
      0, 1, 2, 3,
      4, 5, 4, 7,
      8, 9, 10, 11,
    };
    int[] convertedRows = {
      0, 1, 2, 2,
      4, 5, 4, 7,
      8, 9, 11, 11,
      9, 10, 11, 11,
    };

    TriangleFaceRows actual = MeshFacePacking.CompleteTriangleRows(inputFaces, convertedRows);

    Assert.Equal(
        new[] {
          0, 1, 2, 2, 4, 5, 4, 4, 8, 9, 11, 11,
          4, 4, 7, 7, 9, 10, 11, 11,
        },
        actual.Rows);
    Assert.Equal(new[] { 0, 1, 2, 1, 2 }, actual.SourceFaces);
    Assert.Equal(new UnconvertedQuadCounts(0, 1), actual.UnconvertedQuads);
  }

  [Fact]
  public void ReplaceTiedQuadRowsDoesNotChangeAnUnconvertedQuad() {
    int[] inputFaces = {
      0, 1, 2, 3,
      4, 5, 6, 7,
    };
    double[] vertices = {
      0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0,
      3, 0, 0, 3, 0, 0, 3, 0, 0, 3, 0, 0,
    };
    int[] convertedRows = {
      0, 1, 3, 3,
      4, 5, 6, 7,
      1, 2, 3, 3,
    };

    MeshFacePacking.ReplaceTiedQuadRows(inputFaces, convertedRows, vertices, true);
    TriangleFaceRows actual = MeshFacePacking.CompleteTriangleRows(inputFaces, convertedRows);

    Assert.Equal(
        new[] {
          0, 1, 2, 2, 4, 5, 6, 6,
          0, 2, 3, 3, 4, 6, 7, 7,
        },
        actual.Rows);
    Assert.Equal(new[] { 0, 1, 0, 1 }, actual.SourceFaces);
  }

  private static int[] ThreeFaceInput(int[] middleFace) => new[] {
    0, 1, 2, 3,
    middleFace[0], middleFace[1], middleFace[2], middleFace[3],
    8, 9, 10, 11,
  };

  private static int[] ThreeFaceConvertedRows(int[] middleFace) => new[] {
    0, 1, 2, 2,
    middleFace[0], middleFace[1], middleFace[2], middleFace[3],
    8, 9, 11, 11,
    0, 2, 3, 3,
    9, 10, 11, 11,
  };

  private static double[] RelativeDifferenceQuad(double difference) => new[] {
    0.0, 0.0, 0.0,
    0.5, -0.5, 0.0,
    1.0, 0.0, 0.0,
    0.5, 0.5 + difference, 0.0,
  };

  private static int DistinctCount(int[] values, int offset) =>
      new HashSet<int>(new[] { values[offset], values[offset + 1], values[offset + 2] }).Count;
}
