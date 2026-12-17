#nullable enable

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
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
    Assert.Contains("the check finished", File.ReadAllText(tracePath), StringComparison.Ordinal);
  }

  private static NativeAccess Access(
      Func<string, byte[], (int Status, byte[] Output)> call, params string[] functions) =>
      new NativeAccess(call, () => functions);

  private static (int Status, byte[] Output) Ok(Bundle output) => (0, output.ToBytes());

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
