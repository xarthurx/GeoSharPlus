#nullable enable

using System;
using System.Globalization;
using System.IO;
using System.Reflection;
using Xunit;

namespace Gsp;

public class GspGenericTests {
  private const string CasesVariable = "GSP_CASES_DIR";
  private const string TimeoutVariable = "GSP_FUZZ_TIMEOUT_SECONDS";
  private const string CasesMetadata = "GspCasesDir";

  [Fact]
  public void Replay() => FailIfNeeded(nameof(Replay), GenericChecks.Replay(CasesDirectory(), NativeAccess.Real));

  [Fact]
  public void EachFunctionHasACase() =>
      FailIfNeeded(nameof(EachFunctionHasACase), GenericChecks.EachFunctionHasACase(CasesDirectory(), NativeAccess.Real));

  [Fact]
  public void ThreadsGiveTheSameOutput() =>
      FailIfNeeded(nameof(ThreadsGiveTheSameOutput),
                   GenericChecks.ThreadsGiveTheSameOutput(CasesDirectory(), NativeAccess.Real));

  [Fact]
  public void BadInputDoesNotCrash() =>
      FailIfNeeded(nameof(BadInputDoesNotCrash),
                   GenericChecks.BadInputDoesNotCrash(
                       CasesDirectory(), NativeAccess.Real, TimeLimit(),
                       Path.Combine(AppContext.BaseDirectory, "gsp-last-call.txt")));

  private static string CasesDirectory() {
    string? environmentPath = Environment.GetEnvironmentVariable(CasesVariable);
    if (environmentPath is not null) {
      if (!Path.IsPathFullyQualified(environmentPath)) {
        throw new InvalidOperationException(
            $"{CasesVariable} must be an absolute path, but it is {CaseText.Quote(environmentPath)}.");
      }
      return environmentPath;
    }

    foreach (AssemblyMetadataAttribute attribute in
             typeof(GspGenericTests).Assembly.GetCustomAttributes<AssemblyMetadataAttribute>()) {
      if (attribute.Key != CasesMetadata) {
        continue;
      }
      if (!string.IsNullOrEmpty(attribute.Value) && Path.IsPathFullyQualified(attribute.Value)) {
        return attribute.Value;
      }
      throw new InvalidOperationException(
          $"The assembly metadata {CasesMetadata} must contain an absolute cases folder path.");
    }
    throw new InvalidOperationException(
        $"Set {CasesVariable} to an absolute cases folder path or set the {CasesMetadata} assembly metadata.");
  }

  private static TimeSpan TimeLimit() {
    string? value = Environment.GetEnvironmentVariable(TimeoutVariable);
    if (value is null) {
      return TimeSpan.FromSeconds(30);
    }
    if (!double.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out double seconds) ||
        !double.IsFinite(seconds) || seconds <= 0 || seconds > TimeSpan.MaxValue.TotalSeconds) {
      throw new InvalidOperationException(
          $"{TimeoutVariable} must be a positive number of seconds, but it is {CaseText.Quote(value)}.");
    }
    return TimeSpan.FromSeconds(seconds);
  }

  private static void FailIfNeeded(string check, System.Collections.Generic.IReadOnlyList<string> failures) {
    if (failures.Count == 0) {
      return;
    }
    Assert.Fail($"{check} found {failures.Count} failure(s):\n" +
                string.Join("\n", failures));
  }
}
