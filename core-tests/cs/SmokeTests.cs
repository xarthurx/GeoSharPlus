using System;
using System.Collections.Generic;
using System.IO;
using Xunit;

namespace Gsp.CoreTests;

// Smoke tests of the C# core. They prove that the bundle format and the native calls work
// from end to end. The native library is the library of the example plugin.
public class SmokeTests {
  // A bundle with each dtype, a scalar of each kind, a string and a list of integer lists.
  private static Bundle Sample() {
    return new Bundle()
        .Add("V", new double[] { 0, 1, 2, 3, 4, 5 }, 2, 3)
        .Add("F", new[] { 0, 1, 2 }, 1, 3)
        .Add("mask", new byte[] { 1, 0, 255 })
        .Add("ids", new long[] { 10, -20, long.MaxValue })
        .Add("weights", new[] { 0.5f, 1.5f }, 1, 2)
        .Add("d", 2.5)
        .Add("f", 1.5f)
        .Add("i", -7)
        .Add("l", 1L << 40)
        .Add("b", true)
        .Add("label", "héllo")
        .AddRagged("groups", new[] { new[] { 0, 1 }, Array.Empty<int>(), new[] { 2 } });
  }

  // A square with the side 1 in the xy plane, as one quad. `last` is its last vertex index.
  private static Bundle UnitSquare(int last = 3) {
    return new Bundle()
        .Add("V", new double[] { 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0 }, 4, 3)
        .Add("F", new[] { 0, 1, 2, last }, 1, 4);
  }

  private static void AssertBadInput(string message, Action action) {
    GspException error = Assert.Throws<GspException>(action);
    Assert.Equal(GspStatus.BadInput, error.Status);
    Assert.Equal(message, error.Message);
  }

  [Fact]
  public void BundleSurvivesToBytesAndParse() {
    Bundle before = Sample();
    byte[] bytes = before.ToBytes();
    Bundle after = Bundle.Parse(bytes);

    Assert.Equal(13, after.Count);
    Assert.Equal(before.Names, after.Names);
    for (int i = 0; i < before.Count; i++) {
      Assert.Equal(before.Entries[i].DType, after.Entries[i].DType);
      Assert.Equal(before.Entries[i].Rows, after.Entries[i].Rows);
      Assert.Equal(before.Entries[i].Cols, after.Entries[i].Cols);
      Assert.Equal(before.Entries[i].Data, after.Entries[i].Data);
    }
    Assert.Equal(DType.F64, after.TypeOf("V"));
    Assert.Equal(2, after.Rows("V"));
    Assert.Equal(3, after.Cols("V"));
    Assert.Equal(new double[] { 0, 1, 2, 3, 4, 5 }, after.GetDoubles("V", 3));
    Assert.Equal(new[] { 0, 1, 2 }, after.GetInts("F", 3));
    Assert.Equal(new byte[] { 1, 0, 255 }, after.GetBytes("mask", 1));
    Assert.Equal(new long[] { 10, -20, long.MaxValue }, after.GetLongs("ids"));
    Assert.Equal(new[] { 0.5f, 1.5f }, after.GetFloats("weights", 2));
    Assert.Equal(2.5, after.GetDouble("d"));
    Assert.Equal(1.5f, after.GetFloat("f"));
    Assert.Equal(-7, after.GetInt("i"));
    Assert.Equal(1L << 40, after.GetLong("l"));
    Assert.True(after.GetBool("b"));
    Assert.Equal("héllo", after.GetString("label"));
    Assert.Equal(6, after.Rows("label"));
    Assert.Equal(new[] { new[] { 0, 1 }, Array.Empty<int>(), new[] { 2 } }, after.GetRaggedInts("groups"));
    Assert.Equal(bytes, after.ToBytes());
  }

  [Fact]
  public void EmptyBundleHas16Bytes() {
    byte[] bytes = new Bundle().ToBytes();
    Assert.Equal(16, bytes.Length);
    Assert.Empty(Bundle.Parse(bytes).Names);
  }

  [Fact]
  public void AddRaggedAcceptsArraysAndLists() {
    int[][] arrays = { new[] { 5 }, Array.Empty<int>(), new[] { 6, 7 } };
    var lists = new List<List<int>> { new List<int> { 5 }, new List<int>(), new List<int> { 6, 7 } };
    Bundle fromArrays = new Bundle().AddRagged("r", arrays);
    Bundle fromLists = new Bundle().AddRagged("r", lists);

    Assert.Equal(new[] { "r.values", "r.offsets" }, fromArrays.Names);
    Assert.Equal(new[] { 5, 6, 7 }, fromArrays.GetInts("r.values", 1));
    Assert.Equal(new[] { 0, 1, 1, 3 }, fromArrays.GetInts("r.offsets", 1));
    Assert.Equal(arrays, fromArrays.GetRaggedInts("r"));
    Assert.Equal(fromArrays.ToBytes(), fromLists.ToBytes());
  }

  [Fact]
  public void ParseAndReadErrorsHaveTheSpecMessages() {
    AssertBadInput("the bundle has 0 bytes, but a bundle has 16 bytes or more",
                   () => Bundle.Parse(Array.Empty<byte>()));
    byte[] bytes = Sample().ToBytes();
    bytes[0] = (byte)'X';
    AssertBadInput("the bundle does not start with the magic bytes \"GSPB\"",
                   () => Bundle.Parse(bytes));

    Bundle bundle = UnitSquare();
    AssertBadInput("array \"N\" is missing (the bundle has \"V\", \"F\")",
                   () => bundle.GetDoubles("N"));
    AssertBadInput("array \"V\" must have the type i32, but it has the type f64",
                   () => bundle.GetInts("V"));
    AssertBadInput("array \"V\" must have 2 columns, but its shape is 4 x 3",
                   () => bundle.GetDoubles("V", 2));
    AssertBadInput("array \"V\" must be a scalar (a 1 x 1 array), but its shape is 4 x 3",
                   () => bundle.GetDouble("V"));
    Assert.Throws<ArgumentException>(() => bundle.Add("V", 1.0));
    Assert.Throws<ArgumentException>(() => bundle.Add("W", new double[5], 2, 3));
  }

  [Fact]
  public void NameBytesAndLargeShapeSurviveParse() {
    // One entry "ab" with no elements: the name is at byte 56 and the column count at byte 40.
    byte[] bytes = new Bundle().Add("ab", Array.Empty<int>(), 0, 5).ToBytes();
    Assert.Equal(64, bytes.Length);
    bytes[56] = 0xFF;
    bytes[57] = 0xFE;
    bytes.AsSpan(40, 8).Fill(0xFF);

    Bundle bundle = Bundle.Parse(bytes);
    Assert.Equal("\uDCFF\uDCFE", bundle.Names[0]);
    Assert.Equal(ulong.MaxValue, bundle.Entries[0].Cols);
    Assert.Equal(0, bundle.Rows("\uDCFF\uDCFE"));
    AssertBadInput("array \"??\" must have 2 columns, but its shape is 0 x 18446744073709551615",
                   () => bundle.GetInts("\uDCFF\uDCFE", 2));
    Assert.Throws<GspException>(() => bundle.Cols("\uDCFF\uDCFE"));
    Assert.Equal(bytes, bundle.ToBytes());

    // The C++ reader accepts the same bundle and writes the same bytes.
    Assert.Equal(0, Native.CallRaw("gsp.echo", bytes, out byte[] echo));
    Assert.Equal(bytes, echo);
  }

  [Fact]
  public void EchoReturnsTheSameBytes() {
    byte[] bytes = Sample().ToBytes();
    int status = Native.CallRaw("gsp.echo", bytes, out byte[] output);
    Assert.Equal(0, status);
    Assert.Equal(bytes, output);
  }

  [Fact]
  public void FunctionsListsTheBuiltInsAndTheExamples() {
    IReadOnlyList<string> names = Native.Functions();
    Assert.Contains("gsp.echo", names);
    Assert.Contains("example.mesh_centroid", names);
    Assert.EndsWith("GspExampleNative", Path.GetFileNameWithoutExtension(Native.LibraryPath));
  }

  [Fact]
  public void CoreVersionMatchesTheVersionFile() {
    string version = File.ReadAllText(
        Path.Combine(CoreTestSupport.RepositoryRoot(), "core", "VERSION")).Trim();
    Assert.Equal(version, Native.CoreVersion());
  }

  [Fact]
  public void UnknownFunctionGivesItsStatus() {
    GspException error =
        Assert.Throws<GspException>(() => Native.Call("example.no_such_function"));
    Assert.Equal(GspStatus.UnknownFunction, error.Status);
    Assert.Equal("example.no_such_function", error.Function);
    Assert.Equal("unknown function \"example.no_such_function\". Call \"gsp.list\" for the function names.",
                 error.Message);
  }

  [Fact]
  public void MeshCentroidOfAUnitSquare() {
    Bundle result = Native.Call("example.mesh_centroid", UnitSquare());
    Assert.Equal(1.0, result.GetDouble("area"), 12);
    double[] centroid = result.GetDoubles("centroid", 3);
    Assert.Equal(1, result.Rows("centroid"));
    Assert.Equal(0.5, centroid[0], 12);
    Assert.Equal(0.5, centroid[1], 12);
    Assert.Equal(0.0, centroid[2], 12);
  }

  [Fact]
  public void FaceIndexOutOfRangeGivesTheNativeMessage() {
    GspException error =
        Assert.Throws<GspException>(() => Native.Call("example.mesh_centroid", UnitSquare(4)));
    Assert.Equal(GspStatus.BadInput, error.Status);
    Assert.Equal("example.mesh_centroid", error.Function);
    Assert.Equal("example.mesh_centroid: input \"F\" has the index 4 at row 0, column 3, but \"V\" has 4 rows",
                 error.Message);
  }

  [Fact]
  public void MissingLibraryGivesTheSameErrorEachTime() {
    NativeLoader loader = new NativeLoader("GspNoSuchLibrary", "Test", "");
    GspException first = Assert.Throws<GspException>(() => loader.Call("gsp.list", null));
    GspException second = Assert.Throws<GspException>(() => loader.LibraryPath);

    Assert.Equal(GspStatus.LibraryError, first.Status);
    Assert.Equal("", first.Function);
    Assert.Contains("GspNoSuchLibrary", first.Message);
    Assert.Contains(Path.TrimEndingDirectorySeparator(AppContext.BaseDirectory), first.Message);
    Assert.Contains("the file does not exist", first.Message);
    Assert.NotSame(first, second);
    Assert.Equal(first.Message, second.Message);
    Assert.Throws<InvalidOperationException>(() => loader.SetDirectory(AppContext.BaseDirectory));
  }
}
