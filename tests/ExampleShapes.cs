#nullable enable

using System;
using Gsp;

namespace GspExample.Tests;

// Small input meshes for the tests. Each method returns new arrays.
internal static class ExampleShapes {
  private static readonly double[] CubeVertices = {
    0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0,
    0, 0, 1, 1, 0, 1, 1, 1, 1, 0, 1, 1
  };

  private static readonly int[] CubeQuads = {
    0, 3, 2, 1, 4, 5, 6, 7, 0, 1, 5, 4,
    1, 2, 6, 5, 2, 3, 7, 6, 3, 0, 4, 7
  };

  public static Bundle Cube(bool triangles = false) {
    if (!triangles) {
      return new Bundle()
          .Add("V", (double[])CubeVertices.Clone(), 8, 3)
          .Add("F", (int[])CubeQuads.Clone(), 6, 4);
    }

    int[] faces = new int[36];
    int next = 0;
    for (int i = 0; i < CubeQuads.Length; i += 4) {
      int a = CubeQuads[i];
      int b = CubeQuads[i + 1];
      int c = CubeQuads[i + 2];
      int d = CubeQuads[i + 3];
      faces[next++] = a;
      faces[next++] = b;
      faces[next++] = c;
      faces[next++] = a;
      faces[next++] = c;
      faces[next++] = d;
    }
    return new Bundle()
        .Add("V", (double[])CubeVertices.Clone(), 8, 3)
        .Add("F", faces, 12, 3);
  }

  public static double[] Vertices() => (double[])CubeVertices.Clone();

  public static Bundle Octahedron() {
    double[] vertices = {
      1, 0, 0, -1, 0, 0, 0, 1, 0,
      0, -1, 0, 0, 0, 1, 0, 0, -1
    };
    int[] faces = {
      4, 0, 2, 4, 2, 1, 4, 1, 3, 4, 3, 0,
      5, 2, 0, 5, 1, 2, 5, 3, 1, 5, 0, 3
    };
    return new Bundle().Add("V", vertices, 6, 3).Add("F", faces, 8, 3);
  }

  public static Bundle TransformInput(double[] points, int rows, double[] matrix) =>
      new Bundle().Add("P", points, rows, 3).Add("M", matrix, 4, 4);
}
