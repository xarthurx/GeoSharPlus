#nullable enable

using System;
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
  public void ThreadsCheckRejectsSharedStateAndAcceptsPureOutput() {
    using var folder = new TemporaryFolder();
    Bundle expected = new Bundle().Add("value", 0);
    CoreTestSupport.WriteSuccessCase(
        folder.Path, "example.counter", "case", new Bundle(), expected);
    int counter = 0;
    NativeAccess stateful = Access(
        (_, _) => Ok(new Bundle().Add("value", Interlocked.Increment(ref counter))),
        "example.counter");
    var failures = GenericChecks.ThreadsGiveTheSameOutput(folder.Path, stateful, 4, 5);
    Assert.Contains(failures, line => line.Contains("calls differed", StringComparison.Ordinal));
    Assert.True(failures.Count <= 6);

    NativeAccess pure = Access((_, _) => Ok(expected), "example.counter");
    Assert.Empty(GenericChecks.ThreadsGiveTheSameOutput(folder.Path, pure, 4, 5));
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

  private static (int Status, byte[] Output) Error(int status, string message) =>
      (status, Encoding.UTF8.GetBytes(message));
}
