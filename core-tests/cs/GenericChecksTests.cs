#nullable enable

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json;
using System.Threading;
using Xunit;

namespace Gsp.CoreTests;

public class GenericChecksTests {
  [Fact]
  public void ReplayPassesForTheRecordedResult() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle().Add("x", 4);
    Bundle expected = new Bundle().Add("value", new double[] { 1, 2 }, 1, 2);
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "good", input, expected);
    NativeAccess native = Access((_, _) => Ok(expected), "example.test");
    Assert.Empty(GenericChecks.Replay(folder.Path, native));
  }

  [Fact]
  public void ReplayReportsWarningsThatDifferFromTheRecordedCase() {
    using var folder = new TemporaryFolder();
    Bundle expected = Bundle.Parse(
        new Bundle().Add("__warnings", "one isolated vertex").ToBytes());
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "warning", new Bundle(), expected);
    Bundle actual = new Bundle();

    var failures = GenericChecks.Replay(
        folder.Path, Access((_, _) => Ok(actual), "example.test"));

    Assert.Contains(failures, line => line.Contains("warning count differs", StringComparison.Ordinal));
  }

  [Fact]
  public void ReplayCrashTraceNamesItsCaseAndLeavesTheStartOpen() {
    using var folder = new TemporaryFolder();
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "test.throw_runtime_error", "crash", new Bundle(), new Bundle());
    string tracePath = Path.Combine(folder.Path, "gsp-last-call-Replay.txt");
    NativeAccess crashing = Access(
        static (_, _) => throw new AccessViolationException("simulated native crash"),
        "test.throw_runtime_error");

    Assert.Throws<AccessViolationException>(() =>
        GenericChecks.Replay(folder.Path, crashing, tracePath));

    string[] records = File.ReadAllLines(tracePath);
    using JsonDocument call = JsonDocument.Parse(records[^1]);
    JsonElement start = call.RootElement;
    Assert.Equal("start", start.GetProperty("event").GetString());
    Assert.Equal("Replay", start.GetProperty("test").GetString());
    Assert.Equal("test.throw_runtime_error", start.GetProperty("function").GetString());
    Assert.Equal("test.throw_runtime_error/crash.gspb", start.GetProperty("case").GetString());
    Assert.Equal("first", start.GetProperty("pass").GetString());
    string callId = start.GetProperty("id").GetString()!;
    foreach (string line in records) {
      using JsonDocument record = JsonDocument.Parse(line);
      if (record.RootElement.GetProperty("event").GetString() == "end") {
        Assert.NotEqual(callId, record.RootElement.GetProperty("id").GetString());
      }
    }
  }

  [Fact]
  public void ReplayReportsAChangedArrayValueAndItsIndex() {
    using var folder = new TemporaryFolder();
    Bundle expected = new Bundle().Add("value", new double[] { 1, 2 }, 1, 2);
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "changed", new Bundle(), expected);
    Bundle actual = new Bundle().Add("value", new double[] { 1, 9 }, 1, 2);
    var failures = GenericChecks.Replay(folder.Path, Access((_, _) => Ok(actual), "example.test"));
    Assert.Contains(failures, line => line.Contains("example.test/changed.gspb", StringComparison.Ordinal) &&
                                      line.Contains("array \"value\"", StringComparison.Ordinal) &&
                                      line.Contains("index 1", StringComparison.Ordinal));
  }

  [Fact]
  public void ReplayFirstPassFindsARecordedOutputThatHasAStaleValue() {
    using var folder = new TemporaryFolder();
    // The two cases were recorded in one process. The second output has the factor of the
    // first call: the correct value is 3 * 2 = 6.
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.stale", "k1", StaleCacheFake.Input(3, 1), new Bundle().Add("result", 3));
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.stale", "k2", StaleCacheFake.Input(3, 2), new Bundle().Add("result", 3));
    var fake = new StaleCacheFake();

    var failures = GenericChecks.Replay(folder.Path, fake.Access());

    Assert.Contains(failures, line =>
        line.StartsWith("example.stale/k2.gspb: array \"result\"", StringComparison.Ordinal) &&
        line.Contains("expected 3, actual 6", StringComparison.Ordinal));
    // Two cases give two clears in the first pass. The other two passes give one clear each.
    Assert.Equal(4, fake.Clears);
  }

  [Fact]
  public void ReplayLaterPassesFindAFunctionWhoseResultDependsOnAnEarlierCall() {
    using var folder = new TemporaryFolder();
    // The recorded outputs are correct. The function gives them only with empty caches.
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.stale", "k1", StaleCacheFake.Input(3, 1), new Bundle().Add("result", 3));
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.stale", "k2", StaleCacheFake.Input(3, 2), new Bundle().Add("result", 6));

    var failures = GenericChecks.Replay(folder.Path, new StaleCacheFake().Access());

    Assert.Equal(2, failures.Count);
    Assert.Contains(failures, line =>
        line.StartsWith("example.stale/k2.gspb, second call", StringComparison.Ordinal) &&
        line.Contains("expected 6, actual 3", StringComparison.Ordinal));
    Assert.Contains(failures, line =>
        line.StartsWith("example.stale/k1.gspb, third call", StringComparison.Ordinal) &&
        line.Contains("expected 3, actual 6", StringComparison.Ordinal));
  }

  [Fact]
  public void ReplayReportsOneLineIfTheCachesCannotBeCleared() {
    using var folder = new TemporaryFolder();
    Bundle expected = new Bundle().Add("value", 1);
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "a", new Bundle(), expected);
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "b", new Bundle(), expected);
    var native = new NativeAccess(
        (_, _) => Ok(expected), () => new[] { "example.test" },
        () => throw new InvalidOperationException("no clear"));

    var failures = GenericChecks.Replay(folder.Path, native);

    string line = Assert.Single(failures);
    Assert.Contains("gsp.clear_caches", line, StringComparison.Ordinal);
    Assert.Contains("no clear", line, StringComparison.Ordinal);
  }

  [Fact]
  public void ThreadsClearTheCachesAfterEachReferenceCall() {
    using var folder = new TemporaryFolder();
    Bundle expected = new Bundle().Add("value", 1);
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "a", new Bundle(), expected);
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "b", new Bundle(), expected);
    CoreTestSupport.WriteErrorCase(folder.Path, "example.test", "c", new Bundle(), "bad");
    int calls = 0;
    var callsAtClear = new List<int>();
    var native = new NativeAccess(
        (_, _) => {
          Interlocked.Increment(ref calls);
          return Ok(expected);
        },
        () => new[] { "example.test" },
        () => callsAtClear.Add(Volatile.Read(ref calls)));

    Assert.Empty(GenericChecks.ThreadsGiveTheSameOutput(folder.Path, native, 2, 3));

    // Each success case has 1 reference call and 2 * 3 calls from the threads. The clear is
    // after the reference call and before the threads.
    Assert.Equal(new[] { 1, 8 }, callsAtClear);
  }

  [Fact]
  public void ReplayRunsThreePassesAndMarksTheLaterCalls() {
    using var folder = new TemporaryFolder();
    Bundle expected = new Bundle().Add("value", 0);
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "first", new Bundle().Add("case", 1), expected);
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "second", new Bundle().Add("case", 2), expected);
    var calls = new List<int>();
    var counts = new Dictionary<int, int>();
    NativeAccess native = Access((_, bytes) => {
      int caseNumber = Bundle.Parse(bytes).GetInt("case");
      calls.Add(caseNumber);
      counts.TryGetValue(caseNumber, out int count);
      counts[caseNumber] = count + 1;
      return Ok(new Bundle().Add("value", counts[caseNumber] == 1 ? 0 : 1));
    }, "example.test");

    var failures = GenericChecks.Replay(folder.Path, native);

    // The first pass and the second pass use file order. The third pass uses the opposite
    // order. The fake gives the recorded value only for the first call of each case.
    Assert.Equal(new[] { 1, 2, 1, 2, 2, 1 }, calls);
    Assert.Equal(4, failures.Count);
    Assert.StartsWith("example.test/first.gspb, second call", failures[0], StringComparison.Ordinal);
    Assert.StartsWith("example.test/second.gspb, second call", failures[1], StringComparison.Ordinal);
    Assert.StartsWith("example.test/second.gspb, third call", failures[2], StringComparison.Ordinal);
    Assert.StartsWith("example.test/first.gspb, third call", failures[3], StringComparison.Ordinal);
  }

  [Fact]
  public void ReplayLooseArraysIgnoreValuesAndRowsButCheckDtypeAndColumns() {
    using var folder = new TemporaryFolder();
    string[] loose = { "random" };
    Bundle input(int kind) => new Bundle().Add("kind", kind);
    Bundle expected = new Bundle().Add("random", new double[] { 1, 2 }, 1, 2);
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "rows", input(0), expected,
                                     loose: loose);
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "dtype", input(1), expected,
                                     loose: loose);
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "columns", input(2), expected,
                                     loose: loose);
    NativeAccess native = Access((_, bytes) => Bundle.Parse(bytes).GetInt("kind") switch {
      0 => Ok(new Bundle().Add("random", new double[] { 8, 9, 10, 11 }, 2, 2)),
      1 => Ok(new Bundle().Add("random", new[] { 8, 9, 10, 11 }, 2, 2)),
      _ => Ok(new Bundle().Add("random", new double[] { 8, 9, 10, 11, 12, 13 }, 2, 3)),
    }, "example.test");

    var failures = GenericChecks.Replay(folder.Path, native);

    Assert.DoesNotContain(failures, line => line.Contains("rows.gspb", StringComparison.Ordinal));
    Assert.Contains(failures, line => line.Contains("dtype.gspb", StringComparison.Ordinal) &&
                                      line.Contains("type f64", StringComparison.Ordinal));
    Assert.Contains(failures, line => line.Contains("columns.gspb", StringComparison.Ordinal) &&
                                      line.Contains("expected 2 columns", StringComparison.Ordinal));
  }

  [Fact]
  public void ReplayReportsMissingAndAddedArrays() {
    using var folder = new TemporaryFolder();
    Bundle expected = new Bundle().Add("expected", 1);
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "case", new Bundle(), expected);
    Bundle actual = new Bundle().Add("extra", 2);
    var failures = GenericChecks.Replay(folder.Path, Access((_, _) => Ok(actual), "example.test"));
    Assert.Contains(failures, line => line.Contains("\"expected\" is missing", StringComparison.Ordinal));
    Assert.Contains(failures, line => line.Contains("\"extra\" is not expected", StringComparison.Ordinal));
  }

  [Fact]
  public void ReplayRejectsAnErrorForASuccessCase() {
    using var folder = new TemporaryFolder();
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "case", new Bundle(), new Bundle().Add("value", 1));
    var failures = GenericChecks.Replay(
        folder.Path, Access((_, _) => Error(1, "function error"), "example.test"));
    Assert.Contains(failures, line => line.Contains("status 1", StringComparison.Ordinal));
  }

  [Fact]
  public void ReplayRejectsAResultForAnErrorCase() {
    using var folder = new TemporaryFolder();
    CoreTestSupport.WriteErrorCase(
        folder.Path, "example.test", "case", new Bundle(), "expected text");
    var failures = GenericChecks.Replay(
        folder.Path, Access((_, _) => Ok(new Bundle()), "example.test"));
    Assert.Contains(failures, line => line.Contains("expected an error", StringComparison.Ordinal));
  }

  [Fact]
  public void ReplayRejectsAnErrorWithoutItsExpectedText() {
    using var folder = new TemporaryFolder();
    CoreTestSupport.WriteErrorCase(
        folder.Path, "example.test", "case", new Bundle(), "expected text");
    var failures = GenericChecks.Replay(
        folder.Path, Access((_, _) => Error(1, "different text"), "example.test"));
    Assert.Contains(failures, line => line.Contains("does not contain", StringComparison.Ordinal));
  }

  [Fact]
  public void ReplayRejectsUnknownFunctionStatusForAnErrorCase() {
    using var folder = new TemporaryFolder();
    CoreTestSupport.WriteErrorCase(
        folder.Path, "example.test", "case", new Bundle(), "unknown");
    var failures = GenericChecks.Replay(
        folder.Path, Access((_, _) => Error(2, "unknown"), "example.test"));
    Assert.Contains(failures, line => line.Contains("UnknownFunction", StringComparison.Ordinal));
  }

  [Fact]
  public void ReplayReportsMalformedCaseFiles() {
    using var folder = new TemporaryFolder();
    string path = Path.Combine(folder.Path, "example.test", "bad.gspb");
    Directory.CreateDirectory(Path.GetDirectoryName(path)!);
    File.WriteAllBytes(path, new byte[] { 1 });
    var failures = GenericChecks.Replay(
        folder.Path, Access((_, _) => Ok(new Bundle()), "example.test"));
    Assert.Contains(failures, line => line.Contains("example.test/bad.gspb", StringComparison.Ordinal) &&
                                      line.Contains("not a valid bundle", StringComparison.Ordinal));
  }

  [Fact]
  public void EachFunctionRequiresARegisteredSuccessCaseAndIgnoresBuiltins() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle();
    CoreTestSupport.WriteErrorCase(folder.Path, "example.error_only", "error", input, "bad");
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.has_case", "good", input, new Bundle());
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.ghost", "ghost", input, new Bundle());
    string[] functions = {
      "gsp.echo", "example.error_only", "example.no_case", "example.has_case"
    };
    var failures = GenericChecks.EachFunctionHasACase(
        folder.Path, new NativeAccess((_, _) => Ok(new Bundle()), () => functions));

    Assert.Contains(failures, line => line.Contains("example.error_only", StringComparison.Ordinal) &&
                                      line.Contains("no success case", StringComparison.Ordinal));
    Assert.Contains(failures, line => line.Contains("example.no_case", StringComparison.Ordinal) &&
                                      line.Contains("GspCase.Call", StringComparison.Ordinal));
    Assert.Contains(failures, line => line.Contains("example.ghost/ghost.gspb", StringComparison.Ordinal) &&
                                      line.Contains("not registered", StringComparison.Ordinal));
    Assert.DoesNotContain(failures, line => line.Contains("gsp.echo", StringComparison.Ordinal));
    Assert.DoesNotContain(failures, line => line.Contains("example.has_case", StringComparison.Ordinal));
  }

  [Fact]
  public void ThreadsRejectNondeterministicOutputAndUseAReferenceCall() {
    using var folder = new TemporaryFolder();
    Bundle expected = new Bundle().Add("value", 0);
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.counter", "case", new Bundle(), expected,
        loose: new[] { "value" });
    int counter = 0;
    NativeAccess stateful = Access(
        (_, _) => Ok(new Bundle().Add("value", Interlocked.Increment(ref counter))),
        "example.counter");
    var failures = GenericChecks.ThreadsGiveTheSameOutput(folder.Path, stateful, 4, 5);
    Assert.Contains(failures, line => line.Contains("calls differed", StringComparison.Ordinal));
    Assert.True(failures.Count <= 6);

    Bundle actual = new Bundle().Add("value", 99);
    NativeAccess pure = Access((_, _) => Ok(actual), "example.counter");
    Assert.Empty(GenericChecks.ThreadsGiveTheSameOutput(folder.Path, pure, 4, 5));
  }

  [Fact]
  public void ThreadsAcceptDeterministicOutputDifferentFromTheRecordedCase() {
    using var folder = new TemporaryFolder();
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "case", new Bundle(), new Bundle().Add("value", 0));
    Bundle actual = new Bundle().Add("value", 99);
    NativeAccess native = Access((_, _) => Ok(actual), "example.test");

    Assert.Empty(GenericChecks.ThreadsGiveTheSameOutput(folder.Path, native, 4, 5));
  }

  [Fact]
  public void ThreadsCompareWarningsInEveryOutput() {
    using var folder = new TemporaryFolder();
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "case", new Bundle(), new Bundle());
    int call = 0;
    NativeAccess native = Access((_, _) => {
      string warning = Interlocked.Increment(ref call) == 1 ? "reference" : "worker";
      Bundle output = Bundle.Parse(new Bundle().Add("__warnings", warning).ToBytes());
      return Ok(output);
    }, "example.test");

    var failures = GenericChecks.ThreadsGiveTheSameOutput(folder.Path, native, 1, 1);

    Assert.Contains(failures, line => line.Contains("warning 1 differs", StringComparison.Ordinal));
  }

  [Fact]
  public void BadInputProbesDeclaredMinimumAndMaximum() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle();
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "iterations", input, new Bundle());
    string tracePath = Path.Combine(folder.Path, "trace.txt");
    const string description = "{\"functions\":[{\"name\":\"example.test\",\"inputs\":[{" +
        "\"name\":\"iterations\",\"kind\":\"scalar\",\"dtype\":\"i32\",\"optional\":true," +
        "\"range\":{\"min\":0,\"max\":10,\"min_exclusive\":false}},{" +
        "\"name\":\"id\",\"kind\":\"scalar\",\"dtype\":\"i64\",\"optional\":true," +
        "\"range\":{\"min\":9007199254740993,\"max\":9223372036854775806,\"min_exclusive\":false}}]}]}";
    var seen = new List<int>();
    var seenLong = new List<long>();
    NativeAccess native = new NativeAccess(
        (function, bytes) => {
          if (function == "gsp.describe") {
            return Ok(new Bundle().Add("json", description));
          }
          if (bytes.Length == 0) {
            return Error(3, "empty input");
          }
          Bundle changed = Bundle.Parse(bytes);
          if (changed.Has("iterations") && changed.TypeOf("iterations") == DType.I32 &&
              changed.Rows("iterations") == 1 && changed.Cols("iterations") == 1) {
            seen.Add(changed.GetInt("iterations"));
          }
          if (changed.Has("id") && changed.TypeOf("id") == DType.I64 &&
              changed.Rows("id") == 1 && changed.Cols("id") == 1) {
            seenLong.Add(changed.GetLong("id"));
          }
          return Error(3, "bad input");
        },
        () => new[] { "gsp.describe", "example.test" });

    var failures = GenericChecks.BadInputDoesNotCrash(
        folder.Path, native, TimeSpan.FromSeconds(1), tracePath);

    Assert.Empty(failures);
    Assert.Contains(-1, seen);
    Assert.Contains(11, seen);
    Assert.Contains(9007199254740992L, seenLong);
    Assert.Contains(long.MaxValue, seenLong);
  }

  [Fact]
  public void BadInputUsesAnIndexValueOtherThanTheDeclaredNoneForRaggedValues() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle()
        .Add("groups.values", new[] { 0, -1 }, 2, 1)
        .Add("groups.offsets", new[] { 0, 1, 2 }, 3, 1);
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "indices", input, new Bundle());
    const string description = "{\"functions\":[{\"name\":\"example.test\",\"inputs\":[{" +
        "\"name\":\"groups\",\"kind\":\"ragged\",\"dtype\":\"i32\"," +
        "\"optional\":false,\"index_of\":\"V\",\"index_none\":-1}]}]}";
    string tracePath = Path.Combine(folder.Path, "trace.txt");
    bool sentInvalidIndex = false;

    NativeAccess Native(bool rejectsInvalidIndex) => new NativeAccess(
        (function, bytes) => {
          if (function == "gsp.describe") {
            return Ok(new Bundle().Add("json", description));
          }
          if (bytes.Length == 0) {
            return Error(3, "bad input");
          }
          try {
            Bundle changed = Bundle.Parse(bytes);
            if (changed.Has("groups.values") &&
                changed.GetInts("groups.values").Contains(-2)) {
              sentInvalidIndex = true;
              return rejectsInvalidIndex ? Error(3, "bad index") : Ok(new Bundle());
            }
          } catch (GspException) {
            return Error(3, "bad input");
          }
          return Error(3, "bad input");
        },
        () => new[] { "gsp.describe", "example.test" });

    IReadOnlyList<string> initialFailures = GenericChecks.BadInputDoesNotCrash(
        folder.Path, Native(rejectsInvalidIndex: true), TimeSpan.FromSeconds(1), tracePath);
    Assert.True(initialFailures.Count == 0, string.Join(Environment.NewLine, initialFailures));
    Assert.True(sentInvalidIndex);

    sentInvalidIndex = false;
    IReadOnlyList<string> failures = GenericChecks.BadInputDoesNotCrash(
        folder.Path, Native(rejectsInvalidIndex: false), TimeSpan.FromSeconds(1), tracePath);
    Assert.True(sentInvalidIndex);
    Assert.Contains(failures, line => line.Contains("expected status 3 (BadInput)", StringComparison.Ordinal) &&
                                      line.Contains("groups.values", StringComparison.Ordinal));
  }

  [Fact]
  public void ThreadsReportAFailedReferenceCallWithoutStartingWorkers() {
    using var folder = new TemporaryFolder();
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "case", new Bundle(), new Bundle().Add("value", 1));
    int calls = 0;
    NativeAccess native = Access((_, _) => {
      calls++;
      return Error(1, "reference failed");
    }, "example.test");

    var failures = GenericChecks.ThreadsGiveTheSameOutput(folder.Path, native, 4, 5);

    Assert.Equal(1, calls);
    Assert.Contains(failures, line => line.Contains("reference call", StringComparison.Ordinal) &&
                                      line.Contains("reference failed", StringComparison.Ordinal));
  }

  [Fact]
  public void BadInputTimeoutNamesTheCallAndDoesNotFinishTheTrace() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle().Add("x", 1);
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "case", input, new Bundle());
    string tracePath = Path.Combine(folder.Path, "trace.txt");
    NativeAccess hanging = Access((_, bytes) => {
      if (bytes.Length == 0) {
        Thread.Sleep(Timeout.Infinite);
      }
      return Ok(new Bundle());
    }, "example.test");

    var failures = GenericChecks.BadInputDoesNotCrash(
        folder.Path, hanging, TimeSpan.FromMilliseconds(150), tracePath);
    Assert.Contains(failures, line => line.Contains("function example.test", StringComparison.Ordinal) &&
                                      line.Contains("example.test/case.gspb", StringComparison.Ordinal) &&
                                      line.Contains("no input bundle", StringComparison.Ordinal) &&
                                      line.Contains("remaining calls did not run", StringComparison.Ordinal));
    string trace = File.ReadAllText(tracePath);
    Assert.Contains("example.test/case.gspb", trace, StringComparison.Ordinal);
    Assert.DoesNotContain("check finished", trace, StringComparison.Ordinal);
  }

  [Fact]
  public void BadInputRejectsAnInvalidStatusAndAnInvalidSuccessBundle() {
    using var folder = new TemporaryFolder();
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "case", new Bundle().Add("x", 1), new Bundle());
    string tracePath = Path.Combine(folder.Path, "trace.txt");
    NativeAccess invalidStatus = Access((_, _) => (5, Array.Empty<byte>()), "example.test");
    var statusFailures = GenericChecks.BadInputDoesNotCrash(
        folder.Path, invalidStatus, TimeSpan.FromSeconds(1), tracePath);
    Assert.Contains(statusFailures, line => line.Contains("status 5", StringComparison.Ordinal));

    NativeAccess invalidBundle = Access((_, _) => (0, new byte[] { 1 }), "example.test");
    var bundleFailures = GenericChecks.BadInputDoesNotCrash(
        folder.Path, invalidBundle, TimeSpan.FromSeconds(1), tracePath);
    Assert.Contains(bundleFailures, line => line.Contains("not a valid bundle", StringComparison.Ordinal));
  }

  [Fact]
  public void BadInputPassesForValidResultsAndFinishesTheTrace() {
    using var folder = new TemporaryFolder();
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "case", new Bundle().Add("x", 1), new Bundle());
    string tracePath = Path.Combine(folder.Path, "trace.txt");
    NativeAccess correct = Access((_, _) => Ok(new Bundle()), "example.test");
    Assert.Empty(GenericChecks.BadInputDoesNotCrash(
        folder.Path, correct, TimeSpan.FromSeconds(1), tracePath));
    string[] records = File.ReadAllLines(tracePath);
    var active = new HashSet<string>(StringComparer.Ordinal);
    foreach (string line in records) {
      using JsonDocument record = JsonDocument.Parse(line);
      string eventName = record.RootElement.GetProperty("event").GetString()!;
      string id = record.RootElement.GetProperty("id").GetString()!;
      if (eventName == "start") {
        Assert.True(active.Add(id));
      } else {
        Assert.True(active.Remove(id));
      }
    }
    Assert.Empty(active);
  }

  [Fact]
  public void SmallInputChangesPassForAStableFunctionAndTraceTheCall() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle().Add("values", new double[] { 1, 2, 3, 4, 5, 6, 7, 8 }, 2, 4);
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "stable", input, new Bundle().Add("result", 4.0));
    string tracePath = Path.Combine(folder.Path, "trace.txt");
    int functionCalls = 0;
    NativeAccess native = WithDescription((function, bytes) => {
      if (function == "gsp.describe") {
        return Ok(RangeDescription());
      }
      functionCalls++;
      double changed = Bundle.Parse(bytes).GetDoubles("values")[3];
      Assert.Equal(Math.BitIncrement(4.0), changed);
      return Ok(new Bundle().Add("result", changed));
    });

    IReadOnlyList<string> failures = GenericChecks.SmallInputChangesGiveSmallOutputChanges(
        folder.Path, native, tracePath);

    Assert.Empty(failures);
    Assert.Equal(1, functionCalls);
    string trace = File.ReadAllText(tracePath);
    Assert.Contains("SmallInputChangesGiveSmallOutputChanges", trace, StringComparison.Ordinal);
    Assert.Contains("example.test/stable.gspb", trace, StringComparison.Ordinal);
  }

  [Fact]
  public void SmallInputChangesReportTheFirstValueAndLargestDifference() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle().Add("values", new double[] { 1, 2, 3, 4, 5, 6, 7, 8 }, 2, 4);
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "jump", input, new Bundle().Add("result", 0.0));
    NativeAccess native = WithDescription((function, bytes) => {
      if (function == "gsp.describe") {
        return Ok(RangeDescription());
      }
      return Ok(new Bundle().Add("result", 10.0));
    });

    IReadOnlyList<string> failures = GenericChecks.SmallInputChangesGiveSmallOutputChanges(
        folder.Path, native);

    Assert.Contains(failures, line =>
        line.Contains("function example.test", StringComparison.Ordinal) &&
        line.Contains("example.test/jump.gspb", StringComparison.Ordinal) &&
        line.Contains("array \"result\"", StringComparison.Ordinal) &&
        line.Contains("row 0, column 0", StringComparison.Ordinal) &&
        line.Contains("largest difference 10", StringComparison.Ordinal) &&
        line.Contains("stable: false", StringComparison.Ordinal));
  }

  [Fact]
  public void SmallInputChangesDoNotCompareLooseOutputs() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle().Add("values", new double[] { 1, 2, 3, 4, 5, 6, 7, 8 }, 2, 4);
    CaseFile.ForSuccess("example.test", input,
        new Bundle().Add("result", 1.0).Add("random", new[] { 1, 2 }, 1, 2),
        loose: new[] { "random" })
        .Write(GspCase.CasePath(folder.Path, "example.test", "loose"));
    NativeAccess native = WithDescription((function, bytes) => {
      if (function == "gsp.describe") {
        return Ok(RangeDescription());
      }
      return Ok(new Bundle().Add("result", 1.0).Add("random", new[] { 9, 8, 7 }, 3, 1));
    });

    Assert.Empty(GenericChecks.SmallInputChangesGiveSmallOutputChanges(folder.Path, native));
  }

  [Theory]
  [InlineData(5e-324, true)]  // a denormal number in place of zero: a small change
  [InlineData(1e-6, false)]   // larger than the atol of 1e-9 for an array without scale
  public void SmallInputChangesUseTheScaleOneForAnArrayOfZeros(double changedValue, bool passes) {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle().Add("values", new double[] { 1, 2, 3, 4, 5, 6, 7, 8 }, 2, 4);
    CaseFile.ForSuccess("example.test", input,
        new Bundle().Add("result", new double[] { 0.0, -0.0, 0.0 }))
        .Write(GspCase.CasePath(folder.Path, "example.test", "zeros"));
    NativeAccess native = WithDescription((function, bytes) => {
      if (function == "gsp.describe") {
        return Ok(RangeDescription());
      }
      return Ok(new Bundle().Add("result", new double[] { changedValue, 0.0, -changedValue }));
    });

    IReadOnlyList<string> failures =
        GenericChecks.SmallInputChangesGiveSmallOutputChanges(folder.Path, native);
    Assert.Equal(passes, failures.Count == 0);
  }

  [Fact]
  public void SmallInputChangesSkipCasesMarkedUnstable() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle().Add("values", new double[] { 1, 2, 3, 4, 5, 6, 7, 8 }, 2, 4);
    CaseFile.ForSuccess("example.test", input, new Bundle().Add("result", 4.0), stable: false)
        .Write(GspCase.CasePath(folder.Path, "example.test", "unstable"));
    int functionCalls = 0;
    NativeAccess native = WithDescription((function, bytes) => {
      if (function == "gsp.describe") {
        return Ok(RangeDescription());
      }
      functionCalls++;
      return Ok(new Bundle().Add("result", 4.0));
    });

    Assert.Empty(GenericChecks.SmallInputChangesGiveSmallOutputChanges(folder.Path, native));
    Assert.Equal(0, functionCalls);
  }

  [Fact]
  public void SmallInputChangesMoveAValueDownAtItsDeclaredMaximum() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle().Add("values", new double[] { 1, 2, 3, 10, 5, 6, 7, 8 }, 2, 4);
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "maximum", input, new Bundle().Add("result", 1.0));
    NativeAccess native = WithDescription((function, bytes) => {
      if (function == "gsp.describe") {
        return Ok(RangeDescription(maximum: 10));
      }
      double changed = Bundle.Parse(bytes).GetDoubles("values")[3];
      Assert.Equal(Math.BitDecrement(10.0), changed);
      return Ok(new Bundle().Add("result", 1.0));
    });

    Assert.Empty(GenericChecks.SmallInputChangesGiveSmallOutputChanges(folder.Path, native));
  }

  [Fact]
  public void SmallInputChangesRequireTheRecordedWarnings() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle().Add("values", new double[] { 1, 2, 3, 4, 5, 6, 7, 8 }, 2, 4);
    Bundle recorded = Bundle.Parse(
        new Bundle().Add("result", 1.0).Add("__warnings", "recorded warning").ToBytes());
    CoreTestSupport.WriteSuccessCase(folder.Path, "example.test", "warning", input, recorded);
    NativeAccess native = WithDescription((function, bytes) => {
      if (function == "gsp.describe") {
        return Ok(RangeDescription());
      }
      Bundle changed = Bundle.Parse(
          new Bundle().Add("result", 1.0).Add("__warnings", "changed warning").ToBytes());
      return Ok(changed);
    });

    IReadOnlyList<string> failures = GenericChecks.SmallInputChangesGiveSmallOutputChanges(
        folder.Path, native);

    Assert.Contains(failures, line => line.Contains("array \"__warnings\"", StringComparison.Ordinal) &&
                                      line.Contains("recorded warning", StringComparison.Ordinal) &&
                                      line.Contains("changed warning", StringComparison.Ordinal));
  }

  [Fact]
  public void SmallInputChangesRequireStatusZero() {
    using var folder = new TemporaryFolder();
    Bundle input = new Bundle().Add("values", new double[] { 1, 2, 3, 4, 5, 6, 7, 8 }, 2, 4);
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.test", "error", input, new Bundle().Add("result", 1.0));
    NativeAccess native = WithDescription((function, _) =>
        function == "gsp.describe" ? Ok(RangeDescription()) : Error(1, "function failed"));

    IReadOnlyList<string> failures = GenericChecks.SmallInputChangesGiveSmallOutputChanges(
        folder.Path, native);

    Assert.Contains(failures, line => line.Contains("function example.test", StringComparison.Ordinal) &&
                                      line.Contains("expected status 0", StringComparison.Ordinal) &&
                                      line.Contains("function failed", StringComparison.Ordinal));
  }

  private static NativeAccess WithDescription(
      Func<string, byte[], (int Status, byte[] Output)> call) =>
      new NativeAccess(call, () => new[] { "gsp.describe", "example.test" });

  private static Bundle RangeDescription(double maximum = 100) => new Bundle().Add("json",
      "{\"functions\":[{\"name\":\"example.test\",\"inputs\":[{" +
      "\"name\":\"values\",\"kind\":\"array\",\"dtype\":\"f64\",\"optional\":false," +
      "\"range\":{\"min\":0,\"max\":" + maximum.ToString(System.Globalization.CultureInfo.InvariantCulture) +
      ",\"min_exclusive\":false}}]}]}");

  private static NativeAccess Access(
      Func<string, byte[], (int Status, byte[] Output)> call, params string[] functions) =>
      new NativeAccess(call, () => functions);

  private static (int Status, byte[] Output) Ok(Bundle output) => (0, output.ToBytesWithWarnings());

  // A fake function with a cache whose key is wrong. The result is s * k. The cache keeps
  // k for each s, so its key does not have the input k. A later call with the same s and a
  // different k gets the k of the first call.
  private sealed class StaleCacheFake {
    private readonly Dictionary<int, int> _factorOf = new Dictionary<int, int>();

    public int Clears { get; private set; }

    public static Bundle Input(int s, int k) => new Bundle().Add("s", s).Add("k", k);

    public NativeAccess Access() => new NativeAccess(
        (_, bytes) => {
          Bundle input = Bundle.Parse(bytes);
          int s = input.GetInt("s");
          if (!_factorOf.TryGetValue(s, out int k)) {
            k = input.GetInt("k");
            _factorOf[s] = k;
          }
          return Ok(new Bundle().Add("result", s * k));
        },
        () => new[] { "example.stale" },
        () => {
          Clears++;
          _factorOf.Clear();
        });
  }

  private static (int Status, byte[] Output) Error(int status, string message) =>
      (status, Encoding.UTF8.GetBytes(message));
}
