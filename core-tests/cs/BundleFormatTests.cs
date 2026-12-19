#nullable enable

using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Linq;
using Xunit;

namespace Gsp.CoreTests;

public class BundleFormatTests {
  [Fact]
  public void RoundTripsAllDtypesScalarsStringsRaggedAndEmptyShapes() {
    IReadOnlyList<IReadOnlyList<int>> groups = new IReadOnlyList<int>[] {
      Array.Empty<int>(), new[] { 5, -2 }, Array.Empty<int>()
    };
    var bundle = new Bundle()
        .Add("f64", new double[] { 1.25, -2.5 }, 1, 2)
        .Add("i32", new[] { int.MinValue, 4 })
        .Add("u8", new byte[] { 0, 255 })
        .Add("i64", new long[] { long.MinValue, long.MaxValue })
        .Add("f32", new[] { 0.25f, -8.5f })
        .Add("scalar_f64", 2.5)
        .Add("scalar_i32", -7)
        .Add("scalar_u8", true)
        .Add("scalar_i64", 1L << 40)
        .Add("scalar_f32", 1.5f)
        .Add("empty_string", "")
        .Add("unicode", "雪だるま ☃")
        .AddRagged("empty_lists", Array.Empty<IReadOnlyList<int>>())
        .AddRagged("groups", groups)
        .Add("zero_rows", Array.Empty<double>(), 0, 3)
        .Add("zero_columns", Array.Empty<float>(), 4, 0)
        .Add("one_byte_name", new[] { 9 });
    string longName = new string('n', 255);
    bundle.Add(longName, new[] { 10 });
    for (int i = 0; i < 40; i++) {
      bundle.Add($"entry_{i}", i);
    }

    byte[] bytes = bundle.ToBytes();
    Bundle parsed = Bundle.Parse(bytes);
    Assert.Equal(bundle.Names, parsed.Names);
    Assert.Equal(bundle.Count, parsed.Count);
    for (int i = 0; i < bundle.Count; i++) {
      Assert.Equal(bundle.Entries[i].DType, parsed.Entries[i].DType);
      Assert.Equal(bundle.Entries[i].Rows, parsed.Entries[i].Rows);
      Assert.Equal(bundle.Entries[i].Cols, parsed.Entries[i].Cols);
      Assert.Equal(bundle.Entries[i].Data, parsed.Entries[i].Data);
    }
    Assert.Equal(new[] { Array.Empty<int>(), new[] { 5, -2 }, Array.Empty<int>() },
                 parsed.GetRaggedInts("groups"));
    Assert.Empty(parsed.GetRaggedInts("empty_lists"));
    Assert.Equal(0, parsed.Rows("zero_rows"));
    Assert.Equal(3, parsed.Cols("zero_rows"));
    Assert.Equal(4, parsed.Rows("zero_columns"));
    Assert.Equal(0, parsed.Cols("zero_columns"));
    Assert.Equal(bytes, parsed.ToBytes());
    Assert.Equal(16, new Bundle().ToBytes().Length);
  }

  [Fact]
  public void WriterUsesTheSpecByteLayoutWithoutParsingIt() {
    byte[] actual = new Bundle().Add("x", new[] { 0x11223344, -2 }, 1, 2).ToBytes();
    byte[] expected = new byte[72];
    expected[0] = (byte)'G';
    expected[1] = (byte)'S';
    expected[2] = (byte)'P';
    expected[3] = (byte)'B';
    BinaryPrimitives.WriteUInt32LittleEndian(expected.AsSpan(4), 1);
    BinaryPrimitives.WriteUInt32LittleEndian(expected.AsSpan(8), 1);
    BinaryPrimitives.WriteUInt32LittleEndian(expected.AsSpan(16), 56);
    BinaryPrimitives.WriteUInt32LittleEndian(expected.AsSpan(20), 1);
    BinaryPrimitives.WriteUInt32LittleEndian(expected.AsSpan(24), (uint)DType.I32);
    BinaryPrimitives.WriteUInt64LittleEndian(expected.AsSpan(32), 1);
    BinaryPrimitives.WriteUInt64LittleEndian(expected.AsSpan(40), 2);
    BinaryPrimitives.WriteUInt64LittleEndian(expected.AsSpan(48), 64);
    expected[56] = (byte)'x';
    BinaryPrimitives.WriteInt32LittleEndian(expected.AsSpan(64), 0x11223344);
    BinaryPrimitives.WriteInt32LittleEndian(expected.AsSpan(68), -2);
    Assert.Equal(expected, actual);
  }

  [Fact]
  public void RejectsEachMalformedBundleRule() {
    CoreTestSupport.AssertBadInputContains(new byte[15], "15 bytes");

    byte[] badMagic = new Bundle().ToBytes();
    badMagic[0] = (byte)'X';
    CoreTestSupport.AssertBadInputContains(badMagic, "magic bytes");

    byte[] badVersion = new Bundle().ToBytes();
    BinaryPrimitives.WriteUInt32LittleEndian(badVersion.AsSpan(4), 2);
    CoreTestSupport.AssertBadInputContains(badVersion, "format version 2");

    byte[] shortTable = new Bundle().ToBytes();
    BinaryPrimitives.WriteUInt32LittleEndian(shortTable.AsSpan(8), 1);
    CoreTestSupport.AssertBadInputContains(shortTable, "entries need 56");

    byte[] emptyName = CoreTestSupport.RawBundle(new RawBundleEntry("", 1, 0, 0, Array.Empty<byte>()));
    CoreTestSupport.AssertBadInputContains(emptyName, "empty name");

    string tooLong = new string('x', 256);
    byte[] longName = CoreTestSupport.RawBundle(new RawBundleEntry(tooLong, 1, 0, 0, Array.Empty<byte>()));
    CoreTestSupport.AssertBadInputContains(longName, "maximum is 255");

    byte[] outsideName = CoreTestSupport.RawBundle(new RawBundleEntry("x", 1, 0, 0, Array.Empty<byte>()));
    BinaryPrimitives.WriteUInt32LittleEndian(outsideName.AsSpan(16), (uint)(outsideName.Length - 1));
    BinaryPrimitives.WriteUInt32LittleEndian(outsideName.AsSpan(20), 2);
    CoreTestSupport.AssertBadInputContains(outsideName, "name outside the bundle");

    byte[] duplicateNames = CoreTestSupport.RawBundle(
        new RawBundleEntry("x", 1, 0, 0, Array.Empty<byte>()),
        new RawBundleEntry("x", 1, 0, 0, Array.Empty<byte>()));
    CoreTestSupport.AssertBadInputContains(duplicateNames, "two entries have the name");

    byte[] unknownDtype = CoreTestSupport.RawBundle(new RawBundleEntry("x", 77, 0, 0, Array.Empty<byte>()));
    CoreTestSupport.AssertBadInputContains(unknownDtype, "unknown dtype 77");

    byte[] overflow = CoreTestSupport.RawBundle(new RawBundleEntry("x", 1, 0, 0, Array.Empty<byte>()));
    BinaryPrimitives.WriteUInt64LittleEndian(overflow.AsSpan(32), ulong.MaxValue);
    BinaryPrimitives.WriteUInt64LittleEndian(overflow.AsSpan(40), 2);
    CoreTestSupport.AssertBadInputContains(overflow, "shape 18446744073709551615 x 2");

    byte[] unaligned = CoreTestSupport.RawBundle(new RawBundleEntry("x", 1, 0, 0, Array.Empty<byte>()));
    BinaryPrimitives.WriteUInt64LittleEndian(unaligned.AsSpan(48), 57);
    CoreTestSupport.AssertBadInputContains(unaligned, "not a multiple of 8");

    byte[] outsideData = CoreTestSupport.RawBundle(new RawBundleEntry("x", 1, 0, 0, Array.Empty<byte>()));
    BinaryPrimitives.WriteUInt64LittleEndian(outsideData.AsSpan(32), 1);
    BinaryPrimitives.WriteUInt64LittleEndian(outsideData.AsSpan(40), 1);
    CoreTestSupport.AssertBadInputContains(outsideData, "data outside the bundle");
  }

  [Fact]
  public void WarningsAreReadFromTheReservedArrayAndHiddenFromEntries() {
    byte[] bytes = new Bundle().Add("answer", 42)
        .Add("__warnings", "first warning\nsecond warning")
        .ToBytes();

    Bundle parsed = Bundle.Parse(bytes);

    Assert.Equal(new[] { "answer" }, parsed.Names);
    Assert.Equal(new[] { "first warning", "second warning" }, parsed.Warnings);
    Assert.Equal(bytes, parsed.ToBytesWithWarnings());
    Assert.Empty(Bundle.Parse(parsed.ToBytes()).Warnings);
  }

  [Fact]
  public void RejectsMalformedWarningArrays() {
    CoreTestSupport.AssertBadInputContains(
        new Bundle().Add("__warnings", new[] { 1 }).ToBytes(),
        "must have type u8 and 1 column");
    CoreTestSupport.AssertBadInputContains(
        CoreTestSupport.RawBundle(new RawBundleEntry(
            "__warnings", (uint)DType.U8, 1, 1, new byte[] { 0xFF })),
        "not valid UTF-8");
    CoreTestSupport.AssertBadInputContains(
        new Bundle().Add("__warnings", new string('x', 1025)).ToBytes(),
        "1 to 1024 UTF-8 bytes");
    CoreTestSupport.AssertBadInputContains(
        new Bundle().Add("__warnings", string.Join("\n", Enumerable.Repeat("x", 17))).ToBytes(),
        "maximum is 16");
    CoreTestSupport.AssertBadInputContains(
        new Bundle().Add("__warnings", "").ToBytes(),
        "is empty");
    CoreTestSupport.AssertBadInputContains(
        new Bundle().Add("__warnings", "first\n").ToBytes(),
        "1 to 1024 UTF-8 bytes");
    CoreTestSupport.AssertBadInputContains(
        new Bundle().Add("__warnings", new string('x', 16 * 1024 + 16)).ToBytes(),
        "maximum is 16399");
    CoreTestSupport.AssertBadInputContains(
        new Bundle().Add("__warnings", "bad\0text").ToBytes(),
        "no NUL");
  }

  [Fact]
  public void AccessorsReportMissingTypeShapeAndRaggedOffsetErrors() {
    Bundle bundle = CoreTestSupport.UnitSquare();
    GspException missing = Assert.Throws<GspException>(() => bundle.GetDoubles("N"));
    Assert.Equal(GspStatus.BadInput, missing.Status);
    Assert.Contains("\"V\", \"F\"", missing.Message, StringComparison.Ordinal);
    Assert.Contains("missing", missing.Message, StringComparison.Ordinal);

    GspException wrongType = Assert.Throws<GspException>(() => bundle.GetInts("V"));
    Assert.Contains("must have the type i32", wrongType.Message, StringComparison.Ordinal);
    GspException wrongColumns = Assert.Throws<GspException>(() => bundle.GetDoubles("V", 2));
    Assert.Contains("must have 2 columns", wrongColumns.Message, StringComparison.Ordinal);
    GspException wrongScalar = Assert.Throws<GspException>(() => bundle.GetDouble("V"));
    Assert.Contains("must be a scalar", wrongScalar.Message, StringComparison.Ordinal);

    AssertRaggedError(Array.Empty<int>(), Array.Empty<int>(), "one value or more");
    AssertRaggedError(new[] { 1 }, new[] { 1 }, "must start with 0");
    AssertRaggedError(new[] { 1, 2 }, new[] { 0, 2, 1 }, "must not decrease");
    AssertRaggedError(new[] { 1, 2 }, new[] { 0, 1 }, "must end with the value count");
  }

  [Fact]
  public void AddRejectsDuplicateAndInvalidNames() {
    var bundle = new Bundle().Add("x", 1);
    Assert.Throws<ArgumentException>(() => bundle.Add("x", 2));
    Assert.Throws<ArgumentException>(() => new Bundle().Add("", 1));
    Assert.Throws<ArgumentException>(() => new Bundle().Add(new string('x', 256), 1));
    Assert.Throws<ArgumentException>(() => new Bundle().Add("\uD800", 1));
  }

  private static void AssertRaggedError(int[] values, int[] offsets, string message) {
    Bundle bundle = new Bundle().Add("r.values", values).Add("r.offsets", offsets);
    GspException error = Assert.Throws<GspException>(() => bundle.GetRaggedInts("r"));
    Assert.Equal(GspStatus.BadInput, error.Status);
    Assert.Contains(message, error.Message, StringComparison.Ordinal);
  }
}
