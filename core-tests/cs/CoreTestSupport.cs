#nullable enable

using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.IO;
using System.Text;
using Xunit;

namespace Gsp.CoreTests;

internal static class CoreTestSupport {
  public static Bundle UnitSquare(int last = 3) =>
      new Bundle()
          .Add("V", new double[] { 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0 }, 4, 3)
          .Add("F", new[] { 0, 1, 2, last }, 1, 4);

  public static Bundle UnitCube(bool triangles = false) {
    var vertices = new double[] {
      0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0,
      0, 0, 1, 1, 0, 1, 1, 1, 1, 0, 1, 1
    };
    int[] quads = {
      0, 3, 2, 1, 4, 5, 6, 7, 0, 1, 5, 4,
      1, 2, 6, 5, 2, 3, 7, 6, 3, 0, 4, 7
    };
    if (!triangles) {
      return new Bundle().Add("V", vertices, 8, 3).Add("F", quads, 6, 4);
    }
    int[] faces = new int[36];
    int next = 0;
    for (int i = 0; i < quads.Length; i += 4) {
      int a = quads[i];
      int b = quads[i + 1];
      int c = quads[i + 2];
      int d = quads[i + 3];
      faces[next++] = a;
      faces[next++] = b;
      faces[next++] = c;
      faces[next++] = a;
      faces[next++] = c;
      faces[next++] = d;
    }
    return new Bundle().Add("V", vertices, 8, 3).Add("F", faces, 12, 3);
  }

  public static void WriteSuccessCase(
      string casesDir, string function, string name, Bundle input, Bundle output,
      double? rtol = null, double? atol = null, IReadOnlyList<string>? loose = null) {
    CaseFile.ForSuccess(function, input, output, rtol, atol, loose)
        .Write(GspCase.CasePath(casesDir, function, name));
  }

  public static void WriteErrorCase(
      string casesDir, string function, string name, Bundle input, string error) {
    CaseFile.ForError(function, input, error)
        .Write(GspCase.CasePath(casesDir, function, name));
  }

  public static void AssertBadInputContains(byte[] bytes, string problem) {
    GspException error = Assert.Throws<GspException>(() => Bundle.Parse(bytes));
    Assert.Equal(GspStatus.BadInput, error.Status);
    Assert.Contains(problem, error.Message, StringComparison.Ordinal);
  }

  public static byte[] RawBundle(params RawBundleEntry[] entries) {
    const int headerSize = 16;
    const int entrySize = 40;
    int tableEnd = checked(headerSize + entrySize * entries.Length);
    byte[][] names = new byte[entries.Length][];
    int namesEnd = tableEnd;
    for (int i = 0; i < entries.Length; i++) {
      names[i] = Encoding.UTF8.GetBytes(entries[i].Name);
      namesEnd = checked(namesEnd + names[i].Length);
    }
    int dataOffset = Align8(namesEnd);
    int total = dataOffset;
    for (int i = 0; i < entries.Length; i++) {
      total = checked(total + Align8(entries[i].Data.Length));
    }

    byte[] bytes = new byte[total];
    bytes[0] = (byte)'G';
    bytes[1] = (byte)'S';
    bytes[2] = (byte)'P';
    bytes[3] = (byte)'B';
    BinaryPrimitives.WriteUInt32LittleEndian(bytes.AsSpan(4), 1);
    BinaryPrimitives.WriteUInt32LittleEndian(bytes.AsSpan(8), (uint)entries.Length);
    int nameOffset = tableEnd;
    for (int i = 0; i < entries.Length; i++) {
      RawBundleEntry entry = entries[i];
      Span<byte> record = bytes.AsSpan(headerSize + entrySize * i, entrySize);
      BinaryPrimitives.WriteUInt32LittleEndian(record, (uint)nameOffset);
      BinaryPrimitives.WriteUInt32LittleEndian(record.Slice(4), (uint)names[i].Length);
      BinaryPrimitives.WriteUInt32LittleEndian(record.Slice(8), entry.DType);
      BinaryPrimitives.WriteUInt64LittleEndian(record.Slice(16), entry.Rows);
      BinaryPrimitives.WriteUInt64LittleEndian(record.Slice(24), entry.Cols);
      BinaryPrimitives.WriteUInt64LittleEndian(record.Slice(32), (ulong)dataOffset);
      names[i].CopyTo(bytes, nameOffset);
      entry.Data.CopyTo(bytes, dataOffset);
      nameOffset += names[i].Length;
      dataOffset += Align8(entry.Data.Length);
    }
    return bytes;
  }

  public static string RepositoryRoot() {
    DirectoryInfo? directory = new DirectoryInfo(AppContext.BaseDirectory);
    while (directory is not null) {
      if (File.Exists(Path.Combine(directory.FullName, "core", "VERSION"))) {
        return directory.FullName;
      }
      directory = directory.Parent;
    }
    throw new DirectoryNotFoundException("Could not find core/VERSION above the test output folder.");
  }

  private static int Align8(int value) => checked((value + 7) & ~7);
}

internal readonly record struct RawBundleEntry(string Name, uint DType, ulong Rows, ulong Cols, byte[] Data);

internal sealed class TemporaryFolder : IDisposable {
  public TemporaryFolder() {
    Path = System.IO.Path.Combine(
        System.IO.Path.GetTempPath(), "gsp-core-tests-" + Guid.NewGuid().ToString("N"));
    Directory.CreateDirectory(Path);
  }

  public string Path { get; }

  public void Dispose() {
    if (Directory.Exists(Path)) {
      Directory.Delete(Path, recursive: true);
    }
  }
}
