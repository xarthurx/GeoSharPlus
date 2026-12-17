#nullable enable

using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using Xunit;

namespace Gsp.CoreTests;

public class NativeConformanceTests {
  [Fact]
  public void EchoReturnsEveryTestBundleByteForByte() {
    Bundle[] bundles = {
      new Bundle(),
      new Bundle().Add("f64", new double[] { 1.25, -2.5 }, 1, 2),
      new Bundle().Add("i32", new[] { int.MinValue, int.MaxValue })
          .Add("u8", new byte[] { 0, 255 })
          .Add("i64", new long[] { long.MinValue, long.MaxValue })
          .Add("f32", new[] { 0.25f, -8.5f }),
      new Bundle().Add("label", "héllo 雪")
          .AddRagged("rows", new IReadOnlyList<int>[] {
            Array.Empty<int>(), new[] { 4, -3 }, Array.Empty<int>()
          }),
      new Bundle().Add("empty_rows", Array.Empty<double>(), 0, 3)
          .Add("empty_columns", Array.Empty<int>(), 4, 0)
    };

    foreach (Bundle bundle in bundles) {
      byte[] input = bundle.ToBytes();
      Assert.Equal(0, Native.CallRaw("gsp.echo", input, out byte[] output));
      Assert.Equal(input, output);
    }
  }

  [Fact]
  public void FunctionListHasExactlyTheRegisteredFunctionsInOrdinalOrder() {
    string[] expected = {
      "example.mesh_centroid",
      "example.mesh_summary",
      "example.sample_points",
      "example.smooth_scalar",
      "example.transform_points",
      "example.vertex_adjacency",
      "example.vertex_normals",
      "gsp.clear_caches",
      "gsp.describe",
      "gsp.echo",
      "gsp.info",
      "gsp.list"
    };
    Assert.Equal(expected, Native.Functions());
  }

  [Fact]
  public void InfoMatchesTheVersionFileAndAbiContract() {
    Bundle info = Native.Call("gsp.info");
    string version = File.ReadAllText(
        Path.Combine(CoreTestSupport.RepositoryRoot(), "core", "VERSION")).Trim();
    Assert.Equal(version, info.GetString("core_version"));
    Assert.Equal(2, info.GetInt("abi"));
    Assert.Equal(1, info.GetInt("bundle_format"));
  }

  [Fact]
  public void NativeErrorsHaveTheRequiredStatusAndMessage() {
    GspException unknown = Assert.Throws<GspException>(
        () => Native.Call("example.no_such_function"));
    Assert.Equal(GspStatus.UnknownFunction, unknown.Status);

    GspException missing = Assert.Throws<GspException>(
        () => Native.Call("example.mesh_centroid"));
    Assert.Equal(GspStatus.BadInput, missing.Status);
    Assert.Contains("input \"V\" is missing", missing.Message, StringComparison.Ordinal);

    GspException face = Assert.Throws<GspException>(
        () => Native.Call("example.mesh_centroid", CoreTestSupport.UnitSquare(4)));
    Assert.Equal(GspStatus.BadInput, face.Status);
    Assert.Equal(
        "example.mesh_centroid: input \"F\" has the index 4 at row 0, column 3, but \"V\" has 4 rows",
        face.Message);

    Assert.Equal(3, Native.CallRaw("gsp.echo", new byte[] { 1 }, out byte[] message));
    Assert.Contains("bundle has 1 bytes", System.Text.Encoding.UTF8.GetString(message), StringComparison.Ordinal);
  }

  [Fact]
  public void CSharpAndNativeParsersAgreeOnThousandsOfDeterministicBuffers() {
    Bundle valid = new Bundle()
        .Add("double_values", new double[] { 1.5, double.NaN, double.PositiveInfinity })
        .Add("integer_values", new[] { 2, -7, int.MaxValue })
        .Add("short_name", new byte[] { 0, 1, 255 })
        .Add("unicode", "雪☃")
        .AddRagged("groups", new IReadOnlyList<int>[] { Array.Empty<int>(), new[] { 4, 5 } });
    byte[] original = valid.ToBytes();
    var buffers = new List<byte[]>();

    for (int length = 1; length < original.Length; length++) {
      buffers.Add(original.AsSpan(0, length).ToArray());
    }
    for (int index = 0; index < original.Length; index++) {
      for (int bit = 0; bit < 8; bit++) {
        byte[] changed = (byte[])original.Clone();
        changed[index] ^= (byte)(1 << bit);
        buffers.Add(changed);
      }
      byte[] changedByte = (byte[])original.Clone();
      changedByte[index] ^= 0xFF;
      buffers.Add(changedByte);
    }

    var random = new Random(0x475350);
    for (int i = 0; i < 2048; i++) {
      byte[] bytes = new byte[random.Next(1, 129)];
      random.NextBytes(bytes);
      buffers.Add(bytes);
    }

    foreach (byte[] bytes in buffers) {
      bool csharpAccepts;
      try {
        _ = Bundle.Parse(bytes);
        csharpAccepts = true;
      } catch (GspException error) {
        if (error.Status != GspStatus.BadInput) {
          Assert.Fail($"C# parser returned {error.Status} for {Convert.ToHexString(bytes)}: {error.Message}");
        }
        csharpAccepts = false;
      } catch (Exception error) {
        Assert.Fail($"C# parser threw {error.GetType().Name} for {Convert.ToHexString(bytes)}: {error.Message}");
        return;
      }

      int status = Native.CallRaw("gsp.echo", bytes, out _);
      bool nativeAccepts = status == 0;
      if (csharpAccepts != nativeAccepts) {
        Assert.Fail($"Parser disagreement for {Convert.ToHexString(bytes)}: C# accepted={csharpAccepts}, native status={status}");
      }
    }
    Assert.True(buffers.Count > 4000);
  }

  [Fact]
  public void NativeLoaderSelectsEachSupportedPlatformName() {
    Assert.Equal("GspNative.dll", NativeLoader.FileName(
        "GspNative", true, false, Architecture.X64, out string windowsError));
    Assert.Empty(windowsError);
    Assert.Equal("libGspNative.dylib", NativeLoader.FileName(
        "GspNative", false, true, Architecture.Arm64, out string macError));
    Assert.Empty(macError);
    AssertUnsupportedName(true, false, Architecture.Arm64);
    AssertUnsupportedName(false, true, Architecture.X64);
    AssertUnsupportedName(false, false, Architecture.X64);
  }

  [Fact]
  public async Task FirstLoadIsSafeWhenEightThreadsCallTogether() {
    var loader = new NativeLoader("GspExampleNative", "parallel test", "");
    loader.SetDirectory(Path.GetDirectoryName(Native.LibraryPath)!);
    using var barrier = new Barrier(8);
    Task<string>[] tasks = new Task<string>[8];
    for (int i = 0; i < tasks.Length; i++) {
      tasks[i] = Task.Factory.StartNew(() => {
        barrier.SignalAndWait();
        return loader.Call("gsp.list", null).GetString("names");
      }, TestContext.Current.CancellationToken, TaskCreationOptions.LongRunning, TaskScheduler.Default);
    }
    string[] names = await Task.WhenAll(tasks);
    Assert.All(names, namesForThread => Assert.Equal(names[0], namesForThread));
    Assert.Contains("example.mesh_centroid", names[0], StringComparison.Ordinal);
  }

  private static void AssertUnsupportedName(
      bool windows, bool mac, Architecture architecture) {
    Assert.Null(NativeLoader.FileName("GspNative", windows, mac, architecture, out string error));
    Assert.Contains("supports Windows x64 and macOS arm64", error, StringComparison.Ordinal);
  }
}
