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
}
