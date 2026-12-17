#nullable enable

using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace Gsp;

// The four checks that run for each native function of a plugin. Each check reads the case
// files of a cases folder and returns one line for each failure. An empty list means that
// the check passes. GspGenericTests runs the checks with the native library of the plugin.
// A test of the checks gives a NativeAccess with its own functions.
internal static class GenericChecks {
  // Calls the function of each case file with the recorded input, three times. A success
  // case must give the recorded output (SPEC section 5 has the comparison rule). An error
  // case must give an error whose message contains the recorded text. A malformed case
  // file is a failure.
  //
  // In the first pass, each call starts with empty caches. A recorded output that has a
  // value from an earlier call fails here. The second pass and the third pass keep the
  // caches as the calls leave them. The second pass uses file order, and the third pass
  // uses the opposite order. A function whose result depends on an earlier call fails
  // here. An example is a gsp::Cache whose key does not have each input that its value
  // depends on.
  public static IReadOnlyList<string> Replay(string casesDir, NativeAccess native) {
    ArgumentNullException.ThrowIfNull(casesDir);
    ArgumentNullException.ThrowIfNull(native);
    var failures = new List<string>();
    var caches = new CacheClearer(native);
    IReadOnlyList<LoadedCase> cases = CaseFolder.Load(casesDir);
    foreach (LoadedCase loaded in cases) {
      if (loaded.Case is null) {
        failures.Add($"{loaded.RelativePath}: {loaded.Problem ?? "the case is malformed"}");
        continue;
      }
      caches.Clear();
      ReplayOne(loaded, native, failures, loaded.RelativePath);
    }
    caches.Clear();
    foreach (LoadedCase loaded in cases) {
      ReplayOne(loaded, native, failures,
                $"{loaded.RelativePath}, second call (file order, caches not cleared)");
    }
    caches.Clear();
    for (int i = cases.Count - 1; i >= 0; i--) {
      ReplayOne(cases[i], native, failures,
                $"{cases[i].RelativePath}, third call (opposite order, caches not cleared)");
    }
    caches.Report(failures);
    return failures;
  }

  // Calls the function of one valid case and adds a line for each difference. `label` names
  // the case and the pass in each line.
  private static void ReplayOne(LoadedCase loaded, NativeAccess native, List<string> failures,
                                string label) {
    if (loaded.Case is not { } testCase) {
      return;
    }

    NativeResult result = Call(native, testCase.Function, testCase.Input.ToBytes());
    if (testCase.Error is { } expectedError) {
      if (result.Output is not null) {
        failures.Add($"{label}: expected an error containing \"{expectedError}\", but the call returned a result");
      } else if (result.Status == 2) {
        failures.Add($"{label}: the call returned status 2 (UnknownFunction): {result.Message}");
      } else if (result.Fault is not null) {
        failures.Add($"{label}: {result.Fault}");
      } else if (result.Status is < 1 or > 4) {
        failures.Add($"{label}: expected status 1 to 4, but got {CaseText.Status(result.Status)}");
      } else if (!(result.Message ?? "").Contains(expectedError, StringComparison.Ordinal)) {
        failures.Add($"{label}: the error message does not contain \"{expectedError}\": {CaseText.Quote(result.Message ?? "")}");
      }
      return;
    }

    if (result.Output is null) {
      failures.Add($"{label}: expected status 0 and a result, but {result.Describe()}");
      return;
    }
    foreach (string difference in BundleComparer.Compare(
                 testCase.Output!, result.Output, testCase.Rtol, testCase.Atol, testCase.Loose)) {
      failures.Add($"{label}: {difference}");
    }
  }

  // Each registered function must have one case file or more that expects a result. The
  // built-in "gsp." functions need no case. A case file for a function that is not
  // registered is also a failure.
  public static IReadOnlyList<string> EachFunctionHasACase(string casesDir, NativeAccess native) {
    ArgumentNullException.ThrowIfNull(casesDir);
    ArgumentNullException.ThrowIfNull(native);
    var failures = new List<string>();
    var registered = new HashSet<string>(native.Functions(), StringComparer.Ordinal);
    var successCases = new HashSet<string>(StringComparer.Ordinal);

    foreach (LoadedCase loaded in CaseFolder.Load(casesDir)) {
      if (loaded.Case is not { } testCase) {
        failures.Add($"{loaded.RelativePath}: {loaded.Problem ?? "the case is malformed"}");
        continue;
      }
      if (!registered.Contains(testCase.Function)) {
        failures.Add($"{loaded.RelativePath}: case function {CaseText.Quote(testCase.Function)} is not registered");
      } else if (!testCase.IsErrorCase) {
        successCases.Add(testCase.Function);
      }
    }

    foreach (string function in registered.OrderBy(static name => name, StringComparer.Ordinal)) {
      if (function.StartsWith("gsp.", StringComparison.Ordinal) || successCases.Contains(function)) {
        continue;
      }
      failures.Add($"function {CaseText.Quote(function)} has no success case. Record one with GspCase.Call in a test, then run GSP_RECORD_DIR=\"$PWD/tests/cases\" dotnet test tests");
    }
    return failures;
  }

  // For each success case, one reference call runs first. Then the threads start together
  // and call the function many times. Each output must be equal to the output of the
  // reference call: all arrays and all values, with the tolerances of the case. The check
  // does not use the recorded output, so "__loose" has no effect here. A function with
  // shared state or with random numbers that have no seed fails. The caches are cleared
  // before the threads start: the threads then also make each cached value at the same time.
  public static IReadOnlyList<string> ThreadsGiveTheSameOutput(
      string casesDir, NativeAccess native, int threadCount = 8, int callsPerThread = 25) {
    ArgumentNullException.ThrowIfNull(casesDir);
    ArgumentNullException.ThrowIfNull(native);
    if (threadCount < 1) {
      throw new ArgumentOutOfRangeException(nameof(threadCount), "The thread count must be 1 or more.");
    }
    if (callsPerThread < 1) {
      throw new ArgumentOutOfRangeException(nameof(callsPerThread), "The call count must be 1 or more.");
    }

    var failures = new List<string>();
    var caches = new CacheClearer(native);
    foreach (LoadedCase loaded in CaseFolder.Load(casesDir)) {
      if (loaded.Case is not { IsErrorCase: false } testCase) {
        continue;
      }

      NativeResult reference = Call(native, testCase.Function, testCase.Input.ToBytes());
      if (reference.Output is not { } referenceOutput) {
        failures.Add($"{loaded.RelativePath}: reference call failed: {reference.Describe()}");
        continue;
      }
      caches.Clear();

      var results = new ConcurrentBag<(int Thread, int Call, NativeResult Result)>();
      using var barrier = new Barrier(threadCount);
      Task[] tasks = new Task[threadCount];
      for (int thread = 0; thread < threadCount; thread++) {
        int threadIndex = thread;
        tasks[thread] = Task.Factory.StartNew(() => {
          barrier.SignalAndWait();
          byte[] input = testCase.Input.ToBytes();
          for (int call = 0; call < callsPerThread; call++) {
            results.Add((threadIndex, call, Call(native, testCase.Function, input)));
          }
        }, CancellationToken.None, TaskCreationOptions.LongRunning, TaskScheduler.Default);
      }
      Task.WaitAll(tasks);

      var details = new List<string>();
      int differentCalls = 0;
      foreach (var item in results.OrderBy(static item => item.Thread).ThenBy(static item => item.Call)) {
        IReadOnlyList<string> differences = item.Result.Output is { } actual
            ? BundleComparer.Compare(referenceOutput, actual, testCase.Rtol, testCase.Atol)
            : new[] { item.Result.Describe() };
        if (differences.Count == 0) {
          continue;
        }
        differentCalls++;
        if (details.Count < 5) {
          details.Add($"{loaded.RelativePath}: thread {item.Thread + 1}, call {item.Call + 1}: {differences[0]}");
        }
      }
      if (differentCalls > 0) {
        failures.AddRange(details);
        failures.Add($"{loaded.RelativePath}: {differentCalls} of {threadCount * callsPerThread} calls differed");
      }
    }
    caches.Report(failures);
    return failures;
  }

  // For each success case, sends each changed input of InputMutations. Each call must
  // return a result or an error in the time limit. The trace file gets the call before it
  // starts: if native code stops the process, the file names the call that did it. The
  // check stops at the first call that does not return, because its thread is lost.
  public static IReadOnlyList<string> BadInputDoesNotCrash(
      string casesDir, NativeAccess native, TimeSpan timeLimit, string tracePath) {
    ArgumentNullException.ThrowIfNull(casesDir);
    ArgumentNullException.ThrowIfNull(native);
    ArgumentNullException.ThrowIfNull(tracePath);
    if (timeLimit <= TimeSpan.Zero) {
      throw new ArgumentOutOfRangeException(nameof(timeLimit), "The time limit must be positive.");
    }

    var failures = new List<string>();
    using var trace = new CallTrace(tracePath, nameof(BadInputDoesNotCrash));
    using var worker = new CallWorker(native);
    bool stopped = false;
    try {
      foreach (LoadedCase loaded in CaseFolder.Load(casesDir)) {
        if (loaded.Case is not { IsErrorCase: false } testCase) {
          continue;
        }
        foreach (InputMutation mutation in InputMutations.For(testCase.Input)) {
          trace.BeforeCall(testCase.Function, loaded.RelativePath, mutation.Description);
          bool returned;
          NativeResult result;
          try {
            returned = worker.TryCall(testCase.Function, mutation.ToBytes(), timeLimit, out result);
          } catch (Exception error) {
            failures.Add($"function {testCase.Function}, case file {loaded.RelativePath}, changed input {mutation.Description}: the call raised {error.GetType().Name}: {error.Message}");
            continue;
          }

          if (!returned) {
            failures.Add($"function {testCase.Function}, case file {loaded.RelativePath}, changed input {mutation.Description}: the call did not return within {timeLimit}; the remaining calls did not run");
            stopped = true;
            return failures;
          }
          if (result.Fault is not null) {
            failures.Add($"function {testCase.Function}, case file {loaded.RelativePath}, changed input {mutation.Description}: {result.Fault}");
          } else if (result.Output is null && result.Status is < 1 or > 4) {
            failures.Add($"function {testCase.Function}, case file {loaded.RelativePath}, changed input {mutation.Description}: the call returned invalid status {result.Status}");
          }
        }
      }
      return failures;
    } finally {
      if (!stopped) {
        trace.Finished();
      }
    }
  }

  private static NativeResult Call(NativeAccess native, string function, byte[] input) {
    try {
      return native.Call(function, input);
    } catch (Exception error) {
      return NativeResult.Broken(
          NativeResult.NoStatus, $"the call raised {error.GetType().Name}: {error.Message}");
    }
  }

  // Clears the caches of the native library for a check. If the clear fails, the check
  // continues and gets one failure line: its calls did not start with empty caches.
  private sealed class CacheClearer {
    private readonly NativeAccess _native;
    private string? _problem;

    public CacheClearer(NativeAccess native) {
      _native = native;
    }

    public void Clear() {
      try {
        _native.ClearCaches();
      } catch (GspException error) when (error.Status == GspStatus.LibraryError) {
        // No call can work without the native library.
        throw;
      } catch (Exception error) {
        _problem ??= $"{error.GetType().Name}: {error.Message}";
      }
    }

    public void Report(List<string> failures) {
      if (_problem is not null) {
        failures.Insert(0, "the caches of the native library were not cleared, because the call of " +
                           $"\"gsp.clear_caches\" failed: {_problem}");
      }
    }
  }
}
