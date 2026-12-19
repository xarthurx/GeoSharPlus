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
  public void PackEmptyMeshKeepsFourFaceColumns() {
    int[] packed = MeshFacePacking.PackFaces(
        Array.Empty<MeshFaceIndices>(), static face => face, MeshFaces.Quads, out int columns);

    Assert.Equal(4, columns);
    Assert.Empty(packed);
  }
}
