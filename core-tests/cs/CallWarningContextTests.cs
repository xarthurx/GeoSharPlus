using System;
using System.Linq;
using System.Threading.Tasks;
using Xunit;

namespace Gsp.CoreTests;

// Tests of the scope that GspComponent opens for each Solve call. Native.Call reports the
// warnings of each call to the scope of its caller.
public class CallWarningContextTests {
  [Fact]
  public void AReportWithoutAScopeDoesNothing() {
    CallWarningContext.Report(new[] { "no scope" });
  }

  [Fact]
  public void AScopeCollectsTheReportsOfItsThreadInSequence() {
    CallWarningContext.Scope scope = CallWarningContext.Open();
    CallWarningContext.Report(new[] { "first", "second" });
    CallWarningContext.Report(Array.Empty<string>());
    CallWarningContext.Report(new[] { "third" });
    Assert.Equal(new[] { "first", "second", "third" }, scope.Close());
    Assert.Empty(scope.Close());
  }

  [Fact]
  public void AScopeCollectsTheReportsOfTheThreadsThatItStarts() {
    CallWarningContext.Scope scope = CallWarningContext.Open();
    Parallel.For(0, 8, thread => {
      for (int call = 0; call < 25; call++) {
        CallWarningContext.Report(new[] { $"thread {thread} call {call}" });
      }
    });
    string[] expected = Enumerable.Range(0, 8)
        .SelectMany(thread => Enumerable.Range(0, 25).Select(call => $"thread {thread} call {call}"))
        .OrderBy(text => text, StringComparer.Ordinal)
        .ToArray();
    Assert.Equal(expected, scope.Close().OrderBy(text => text, StringComparer.Ordinal));
  }

  [Fact]
  public async Task AReportAfterCloseIsDropped() {
    CallWarningContext.Scope scope = CallWarningContext.Open();
    var release = new TaskCompletionSource();
    // The task starts in the scope and reports after the scope is closed.
    Task late = Task.Run(async () => {
      await release.Task;
      CallWarningContext.Report(new[] { "too late" });
    }, TestContext.Current.CancellationToken);
    Assert.Empty(scope.Close());
    release.SetResult();
    await late;
    Assert.Empty(scope.Close());
  }

  [Fact]
  public void CloseRestoresTheScopeThatWasOpenBefore() {
    CallWarningContext.Scope outer = CallWarningContext.Open();
    CallWarningContext.Report(new[] { "outer 1" });
    CallWarningContext.Scope inner = CallWarningContext.Open();
    CallWarningContext.Report(new[] { "inner" });
    Assert.Equal(new[] { "inner" }, inner.Close());
    CallWarningContext.Report(new[] { "outer 2" });
    Assert.Equal(new[] { "outer 1", "outer 2" }, outer.Close());
  }
}
