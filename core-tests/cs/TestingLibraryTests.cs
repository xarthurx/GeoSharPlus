#nullable enable

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Xunit;

namespace Gsp.CoreTests;

public class TestingLibraryTests {
  [Fact]
  public void CallExpectErrorAcceptsMatchingAndOmittedStatus() {
    Bundle input = MeshWithoutFaces();

    GspException withoutStatus = GspCase.CallExpectError(
        null, "example.mesh_centroid", "no_faces_without_status", input,
        "the mesh has no faces");
    Assert.Equal(GspStatus.FunctionError, withoutStatus.Status);

    GspException withStatus = GspCase.CallExpectError(
        null, "example.mesh_centroid", "no_faces_with_status", input,
        "the mesh has no faces", GspStatus.FunctionError);
    Assert.Equal(GspStatus.FunctionError, withStatus.Status);
  }

  [Fact]
  public void CallExpectErrorReportsExpectedAndActualStatus() {
    Exception wrongStatus = Assert.ThrowsAny<Exception>(() =>
        GspCase.CallExpectError(
            null, "example.mesh_centroid", "no_faces_wrong_status",
            MeshWithoutFaces(), "the mesh has no faces", GspStatus.BadInput));

    Assert.Contains("Expected status: 3 (BadInput)", wrongStatus.Message);
    Assert.Contains("Actual status:   1 (FunctionError)", wrongStatus.Message);
  }

  [Fact]
  public void CallExpectErrorDoesNotAcceptBadInputAsFunctionError() {
    Bundle input = new Bundle()
        .Add("V", new double[15], 5, 3)
        .Add("F", new[] { 0, 1, 2, 3, 4 }, 1, 5);
    Exception wrongStatus = Assert.ThrowsAny<Exception>(() =>
        GspCase.CallExpectError(
            null, "example.mesh_centroid", "five_columns_wrong_status", input,
            "must have 3 or 4 columns", GspStatus.FunctionError));

    Assert.Contains("Expected status: 1 (FunctionError)", wrongStatus.Message);
    Assert.Contains("Actual status:   3 (BadInput)", wrongStatus.Message);
  }

  private static Bundle MeshWithoutFaces() =>
      new Bundle()
          .Add("V", new double[] { 0, 0, 0 }, 1, 3)
          .Add("F", Array.Empty<int>(), 0, 4);

  [Fact]
  public void BundleComparerUsesTolerancesAndSpecialValueRules() {
    Bundle expected = new Bundle()
        .Add("near", 1.0)
        .Add("nan", double.NaN)
        .Add("positive_infinity", double.PositiveInfinity)
        .Add("finite", 2.0);
    Bundle within = new Bundle()
        .Add("near", 1.0 + 1e-9)
        .Add("nan", double.NaN)
        .Add("positive_infinity", double.PositiveInfinity)
        .Add("finite", 2.0);
    Assert.Empty(BundleComparer.Compare(expected, within, 1e-9, 1e-9));

    Bundle beyond = new Bundle()
        .Add("near", 1.0 + 3e-9)
        .Add("nan", double.NaN)
        .Add("positive_infinity", double.PositiveInfinity)
        .Add("finite", 2.0);
    Assert.Contains("array \"near\"", BundleComparer.Compare(expected, beyond, 1e-9, 1e-9)[0]);
    Assert.False(BundleComparer.ValuesAreEqual(double.PositiveInfinity, 1.0, 100, 100));
    Assert.False(BundleComparer.ValuesAreEqual(1.0, double.PositiveInfinity, 100, 100));
    Assert.False(BundleComparer.ValuesAreEqual(double.PositiveInfinity, 1.0, 100, 0));
    Assert.False(BundleComparer.ValuesAreEqual(double.PositiveInfinity, 1.0, 0, 100));
    Assert.False(BundleComparer.ValuesAreEqual(1.0, double.PositiveInfinity, 100, 0));
    Assert.False(BundleComparer.ValuesAreEqual(1.0, double.PositiveInfinity, 0, 100));
    Assert.False(BundleComparer.ValuesAreEqual(
        double.NegativeInfinity, double.PositiveInfinity, 0, 0));
    Assert.True(BundleComparer.ValuesAreEqual(
        float.PositiveInfinity, float.PositiveInfinity, 0, 0));
    Assert.True(BundleComparer.ValuesAreEqual(double.NaN, double.NaN, 0, 0));
  }

  [Fact]
  public void BundleComparerReportsNamesDtypesAndShapes() {
    Bundle expected = new Bundle().Add("value", new double[] { 1, 2 }, 1, 2).Add("gone", 3);
    Bundle actual = new Bundle().Add("value", new[] { 1, 2 }, 2, 1).Add("extra", true);
    IReadOnlyList<string> differences = BundleComparer.Compare(expected, actual, 0, 0);
    Assert.Contains(differences, line => line.Contains("type f64", StringComparison.Ordinal));
    Assert.Contains(differences, line => line.Contains("shape 1 x 2", StringComparison.Ordinal));
    Assert.Contains(differences, line => line.Contains("\"gone\" is missing", StringComparison.Ordinal));
    Assert.Contains(differences, line => line.Contains("\"extra\" is not expected", StringComparison.Ordinal));
  }

  [Fact]
  public void BundleComparerRequiresTheSameWarningsInTheSameOrder() {
    Bundle expected = Bundle.Parse(new Bundle().Add("__warnings", "first\nsecond").ToBytes());
    Bundle same = Bundle.Parse(new Bundle().Add("__warnings", "first\nsecond").ToBytes());
    Bundle changed = Bundle.Parse(new Bundle().Add("__warnings", "second\nfirst").ToBytes());

    Assert.Empty(BundleComparer.Compare(expected, same, 0, 0));
    IReadOnlyList<string> differences = BundleComparer.Compare(expected, changed, 0, 0);
    Assert.Equal(2, differences.Count);
    Assert.Contains(differences, line => line.Contains("warning 1 differs", StringComparison.Ordinal));
    Assert.Contains(differences, line => line.Contains("warning 2 differs", StringComparison.Ordinal));
  }

  [Fact]
  public void CaseFileRoundTripsSuccessAndErrorCases() {
    Bundle input = new Bundle().Add("label", "雪").Add("ids", new[] { 2, 7 });
    Bundle output = new Bundle().Add("result", new double[] { 1, 2 }, 1, 2);
    CaseFile success = CaseFile.ForSuccess(
        "example.test", input, output, 1e-8, 1e-10, new[] { "result" });
    CaseFile parsedSuccess = CaseFile.FromBundle(Bundle.Parse(success.ToBytes()));
    Assert.Equal("example.test", parsedSuccess.Function);
    Assert.Equal("雪", parsedSuccess.Input.GetString("label"));
    Assert.Equal(new[] { 2, 7 }, parsedSuccess.Input.GetInts("ids"));
    Assert.Equal(new double[] { 1, 2 }, parsedSuccess.Output!.GetDoubles("result"));
    Assert.Equal(1e-8, parsedSuccess.Rtol);
    Assert.Equal(1e-10, parsedSuccess.Atol);
    Assert.Equal(new[] { "result" }, parsedSuccess.Loose!);

    CaseFile error = CaseFile.ForError("example.test", input, "face is invalid");
    CaseFile parsedError = CaseFile.FromBundle(Bundle.Parse(error.ToBytes()));
    Assert.True(parsedError.IsErrorCase);
    Assert.Equal("face is invalid", parsedError.Error);
    Assert.Null(parsedError.Output);

    using var folder = new TemporaryFolder();
    string path = Path.Combine(folder.Path, "example.test", "round_trip.gspb");
    success.Write(path);
    CaseFile read = CaseFile.Read(path);
    Assert.Equal(success.ToBytes(), read.ToBytes());
  }

  [Fact]
  public void StableFlagWritesAndReadsTheUnstableCaseMarker() {
    Bundle input = new Bundle().Add("x", 1);
    Bundle output = new Bundle().Add("result", 2);
    CaseFile stable = CaseFile.ForSuccess("example.test", input, output);
    CaseFile unstable = CaseFile.ForSuccess("example.test", input, output, stable: false);

    CaseFile parsedStable = CaseFile.FromBundle(Bundle.Parse(stable.ToBytes()));
    Bundle unstableBundle = Bundle.Parse(unstable.ToBytes());
    CaseFile parsedUnstable = CaseFile.FromBundle(unstableBundle);

    Assert.True(parsedStable.IsStable);
    Assert.True(unstableBundle.GetBool("__unstable"));
    Assert.False(parsedUnstable.IsStable);
    Assert.Equal(unstable.ToBytes(), parsedUnstable.ToBytes());
  }

  [Fact]
  public void GspCaseCallRecordsTheUnstableOptOut() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle()
        .Add("P", new double[] { 1, 2, 3 }, 1, 3)
        .Add("M", new double[] {
          1, 0, 0, 0,
          0, 1, 0, 0,
          0, 0, 1, 0,
          0, 0, 0, 1
        }, 4, 4);

    GspCase.Call(folder.Path, "example.transform_points", "unstable", input, stable: false);

    CaseFile recorded = CaseFile.Read(
        GspCase.CasePath(folder.Path, "example.transform_points", "unstable"));
    Assert.False(recorded.IsStable);
  }

  [Fact]
  public void CaseFileRecordsWarningsAsOutputMetadata() {
    Bundle input = new Bundle().Add("x", 1);
    Bundle output = Bundle.Parse(
        new Bundle().Add("answer", 42).Add("__warnings", "isolated vertex").ToBytes());

    CaseFile recorded = CaseFile.ForSuccess("example.test", input, output);
    CaseFile loaded = CaseFile.FromBundle(Bundle.Parse(recorded.ToBytes()));

    Assert.Equal(new[] { "isolated vertex" }, loaded.Output!.Warnings);
    Assert.DoesNotContain("__warnings", loaded.Output.Names);
    Assert.Equal(recorded.ToBytes(), loaded.ToBytes());
  }

  [Fact]
  public void CaseFileRejectsEachMalformedEntryForm() {
    AssertMalformed(new Bundle(), "entry \"__fn\" is missing");
    AssertMalformed(new Bundle().Add("__fn", "Bad.Name"), "which is not a function name");
    AssertMalformed(new Bundle().Add("__fn", 1), "must be a string");
    AssertMalformed(new Bundle().Add("__fn", new byte[] { 1, 2 }, 1, 2), "must be a string");
    AssertMalformed(new Bundle().Add("__fn", new byte[] { 255 }), "not valid UTF-8");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("__error", 2), "must be a string");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("__error", new byte[] { 255 }), "not valid UTF-8");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("__error", ""), "is an empty string");

    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("out/value", 2)
        .Add("__error", "bad"), "has the entry \"__error\"");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("out/value", 2)
        .Add("__loose", "missing"), "loose name \"missing\" is not an \"out/\" entry");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("__error", "bad")
        .Add("__loose", "value"), "has the entry \"__error\" and the entry \"__loose\"");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("other", 2),
        "is not an entry of a case file");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("in/", 2),
        "has no array name after");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("out/", 2),
        "has no array name after");

    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("__rtol", 1),
        "must be an f64 scalar");
    AssertMalformed(new Bundle().Add("__fn", "example.test")
        .Add("__rtol", new double[] { 1, 2 }, 1, 2), "must be an f64 scalar");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("__rtol", double.NaN),
        "a tolerance must be 0 or larger");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("__atol", -1.0),
        "a tolerance must be 0 or larger");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("__unstable", false),
        "entry \"__unstable\" must be the true boolean value");
    AssertMalformed(new Bundle().Add("__fn", "example.test").Add("__error", "bad")
        .Add("__unstable", true), "has the entry \"__error\" and the entry \"__unstable\"");
  }

  [Fact]
  public void CaseFolderLoadsOnlyCasesAtTheFunctionPath() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle().Add("x", 1);
    Bundle output = new Bundle().Add("y", 2);
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "valid", input, output);
    CaseFile.ForSuccess("example.test", input, output)
        .Write(Path.Combine(folder.Path, "wrong_folder", "bad.gspb"));
    File.WriteAllBytes(Path.Combine(folder.Path, "example.test", "malformed.gspb"), new byte[] { 1 });

    IReadOnlyList<string> paths = CaseFolder.Find(folder.Path);
    Assert.Equal(new[] {
      "example.test/valid.gspb",
      "example.test/malformed.gspb",
      "wrong_folder/bad.gspb"
    }.OrderBy(static path => path, StringComparer.Ordinal), paths);
    IReadOnlyList<LoadedCase> loaded = CaseFolder.Load(folder.Path);
    Assert.Equal(3, loaded.Count);
    Assert.Contains(loaded, item => item.RelativePath == "example.test/valid.gspb" && item.Case is not null);
    Assert.Contains(loaded, item => item.RelativePath == "example.test/malformed.gspb" &&
                                    item.Problem!.Contains("not a valid bundle", StringComparison.Ordinal));
    Assert.Contains(loaded, item => item.RelativePath == "wrong_folder/bad.gspb" &&
                                    item.Problem!.Contains("must be at", StringComparison.Ordinal));
    Assert.Empty(CaseFolder.Load(Path.Combine(folder.Path, "missing")));
  }

  [Fact]
  public void InputMutationsAreStableAndDoNotChangeTheInputArrays() {
    Bundle input = new Bundle()
        .Add("V", new double[] { 0, 1, 2, 3, 4, 5 }, 2, 3)
        .Add("F", new[] { 0, 1, 2, 3, 4, 5 }, 2, 3)
        .Add("vertex_count", 6)
        .Add("weights", new[] { 0.5f, 1.5f });
    Array[] before = input.Entries.Select(static entry => (Array)entry.Data.Clone()).ToArray();
    IReadOnlyList<InputMutation> first = InputMutations.For(input);
    IReadOnlyList<InputMutation> second = InputMutations.For(input);
    Assert.Equal(first.Select(static item => item.Description), second.Select(static item => item.Description));
    Assert.Equal(first.Select(static item => Convert.ToHexString(item.ToBytes())),
                 second.Select(static item => Convert.ToHexString(item.ToBytes())));
    for (int i = 0; i < input.Count; i++) {
      Assert.Equal(before[i], input.Entries[i].Data);
    }

    string[] descriptions = first.Select(static item => item.Description).ToArray();
    Assert.Contains(InputMutations.NoInputBundle, descriptions);
    Assert.Contains("\"V\": the entry is removed", descriptions);
    Assert.Contains("\"V\": the array has 0 rows", descriptions);
    Assert.Contains("\"V\": the array has only the first 1 of its 2 rows", descriptions);
    Assert.Contains("\"V\": the type is i32 in place of f64, and all values are 0", descriptions);
    Assert.Contains("\"V\": all values are NaN", descriptions);
    Assert.Contains("\"V\": all values are +Infinity", descriptions);
    Assert.Contains("\"V\": all values are 0", descriptions);
    Assert.Contains("\"V\": the first value is NaN", descriptions);
    Assert.Contains("\"F\": all values are -1", descriptions);
    Assert.Contains("\"F\": all values are 2147483647", descriptions);
    Assert.Contains("\"F\": the first value is -1", descriptions);
    Assert.Contains("\"F\": the first value is 2147483647", descriptions);
    Assert.Contains("\"F\": the last value is -1", descriptions);
    Assert.Contains("\"F\": the last value is 2147483647", descriptions);
    Assert.Contains("\"F\": each value is 1 larger", descriptions);
    Assert.Contains("\"vertex_count\": the value is -1", descriptions);
    Assert.Contains("\"vertex_count\": the value is 0", descriptions);
    Assert.Contains("\"vertex_count\": the value is 1 larger", descriptions);
    Assert.Contains("\"weights\": all values are NaN", descriptions);
    Assert.Contains("\"weights\": all values are +Infinity", descriptions);
    Assert.Contains("\"weights\": all values are 0", descriptions);
    Assert.Contains("\"weights\": the first value is NaN", descriptions);
  }

  [Fact]
  public void OneUlpChangeUpdatesOnlyEligibleFiniteValues() {
    double[] wide = Enumerable.Repeat(1.0, 18).ToArray();
    wide[3] = 0.0;
    wide[10] = double.NaN;
    wide[17] = double.NegativeInfinity;
    float[] narrow = Enumerable.Repeat(1.0f, 18).ToArray();
    narrow[3] = 0.0f;
    narrow[10] = float.MaxValue;
    narrow[17] = float.PositiveInfinity;
    Bundle input = new Bundle()
        .Add("wide", wide, 3, 6)
        .Add("narrow", narrow, 3, 6)
        .Add("scalar", 2.0)
        .Add("ids", new[] { 1, 2, 3, 4 }, 2, 2)
        .Add("label", "unchanged");

    Bundle changed = InputMutations.OneUlpChange(input);

    Assert.Equal(Math.BitIncrement(0.0), changed.GetDoubles("wide")[3]);
    Assert.True(double.IsNaN(changed.GetDoubles("wide")[10]));
    Assert.Equal(double.NegativeInfinity, changed.GetDoubles("wide")[17]);
    Assert.Equal(MathF.BitIncrement(0.0f), changed.GetFloats("narrow")[3]);
    Assert.Equal(MathF.BitDecrement(float.MaxValue), changed.GetFloats("narrow")[10]);
    Assert.Equal(float.PositiveInfinity, changed.GetFloats("narrow")[17]);
    Assert.Equal(2.0, changed.GetDouble("scalar"));
    Assert.Equal(new[] { 1, 2, 3, 4 }, changed.GetInts("ids"));
    Assert.Equal("unchanged", changed.GetString("label"));
    Assert.Equal(0.0, input.GetDoubles("wide")[3]);
    Assert.Equal(0.0f, input.GetFloats("narrow")[3]);
  }

  [Fact]
  public void InputMutationsProbeBelowAnExclusiveFloatingMinimum() {
    Bundle input = new Bundle().Add("positive", 1.0);
    var ranges = new Dictionary<string, InputValuePolicy>(StringComparer.Ordinal) {
      ["positive"] = new InputValuePolicy(
          DType.F64, false, true, true, null, null, 0.0, null)
    };

    InputMutation mutation = Assert.Single(
        InputMutations.For(input, ranges), static item => item.MustBeBadInput);
    double value = Bundle.Parse(mutation.ToBytes()).GetDouble("positive");

    Assert.True(value < 0.0);
  }

  [Fact]
  public void InputMutationsSkipRangeProbesWithoutFiniteF32OrF64Neighbors() {
    Bundle input = new Bundle()
        .Add("wide", new[] { -double.MaxValue, double.MaxValue })
        .Add("narrow", new[] { -float.MaxValue, float.MaxValue });
    var ranges = new Dictionary<string, InputValuePolicy>(StringComparer.Ordinal) {
      ["wide"] = new InputValuePolicy(
          DType.F64, false, false, false, null, null,
          -double.MaxValue, double.MaxValue),
      ["narrow"] = new InputValuePolicy(
          DType.F32, false, false, false, null, null,
          -(double)float.MaxValue, (double)float.MaxValue)
    };

    IReadOnlyList<InputMutation> mutations = InputMutations.For(input, ranges);

    Assert.DoesNotContain(mutations, static item => item.MustBeBadInput);
  }

  private static void AssertMalformed(Bundle bundle, string problem) {
    GspException error = Assert.Throws<GspException>(() => CaseFile.FromBundle(bundle));
    Assert.Equal(GspStatus.BadInput, error.Status);
    Assert.Contains(problem, error.Message, StringComparison.Ordinal);
  }
}
