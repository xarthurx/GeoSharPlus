#nullable enable
// GeoSharPlus core: the comparison of two bundles. core/SPEC.md section 5 has the rule.
using System;
using System.Collections.Generic;
using System.Globalization;
using static System.FormattableString;

namespace Gsp;

internal static class BundleComparer {
  // Returns one line for each difference between the two bundles. An empty list means that
  // the bundles are equal. The entry order does not matter.
  public static IReadOnlyList<string> Compare(Bundle expected, Bundle actual, double rtol, double atol,
                                              IReadOnlyList<string>? loose = null) {
    ArgumentNullException.ThrowIfNull(expected);
    ArgumentNullException.ThrowIfNull(actual);

    HashSet<string>? looseNames = loose is { Count: > 0 }
        ? new HashSet<string>(loose, StringComparer.Ordinal)
        : null;

    var actualByName = new Dictionary<string, BundleEntry>(StringComparer.Ordinal);
    foreach (BundleEntry entry in actual.Entries) {
      actualByName[entry.Name] = entry;
    }

    var lines = new List<string>();
    int commonWarnings = Math.Min(expected.Warnings.Count, actual.Warnings.Count);
    for (int i = 0; i < commonWarnings; i++) {
      if (!string.Equals(expected.Warnings[i], actual.Warnings[i], StringComparison.Ordinal)) {
        lines.Add($"warning {i + 1} differs: expected {CaseText.Quote(expected.Warnings[i])}, " +
                  $"actual {CaseText.Quote(actual.Warnings[i])}");
      }
    }
    if (expected.Warnings.Count != actual.Warnings.Count) {
      lines.Add($"warning count differs: expected {expected.Warnings.Count}, " +
                $"actual {actual.Warnings.Count}");
    }
    var expectedNames = new HashSet<string>(StringComparer.Ordinal);
    foreach (BundleEntry e in expected.Entries) {
      expectedNames.Add(e.Name);
      string label = "array " + CaseText.Quote(e.Name);
      if (!actualByName.TryGetValue(e.Name, out BundleEntry a)) {
        lines.Add($"{label} is missing: expected {CaseText.TypeAndShape(e)}, " +
                  "but the actual bundle has no array with this name");
        continue;
      }
      bool isLoose = looseNames?.Contains(e.Name) == true;
      bool sameType = a.DType == e.DType;
      bool sameColumns = a.Cols == e.Cols;
      bool sameShape = a.Rows == e.Rows && sameColumns;
      if (!sameType) {
        lines.Add($"{label}: expected the type {Bundle.DTypeName(e.DType)}, " +
                  $"but the actual type is {Bundle.DTypeName(a.DType)}");
      }
      if (isLoose && !sameColumns) {
        lines.Add($"{label}: expected {e.Cols} columns, but the actual array has {a.Cols} columns");
      } else if (!isLoose && !sameShape) {
        lines.Add($"{label}: expected the shape {CaseText.Shape(e.Rows, e.Cols)}, " +
                  $"but the actual shape is {CaseText.Shape(a.Rows, a.Cols)}");
      }
      if (!isLoose && sameType && sameShape && CompareValues(label, e, a, rtol, atol) is { } line) {
        lines.Add(line);
      }
    }
    foreach (BundleEntry a in actual.Entries) {
      if (!expectedNames.Contains(a.Name)) {
        lines.Add($"array {CaseText.Quote(a.Name)} is not expected: the actual bundle has it " +
                  $"({CaseText.TypeAndShape(a)}), but the expected bundle does not");
      }
    }
    return lines;
  }

  // The SPEC rule for one f64 or f32 value. The three clauses are the three clauses of the SPEC.
  // The tolerance applies only to two finite values: without that condition, the product
  // rtol * |infinity| would make an expected infinity equal to each finite value.
  public static bool ValuesAreEqual(double actual, double expected, double rtol, double atol) =>
      (double.IsFinite(actual) && double.IsFinite(expected)
       && Math.Abs(actual - expected) <= atol + rtol * Math.Abs(expected))
      || (double.IsNaN(actual) && double.IsNaN(expected))
      || (double.IsInfinity(actual) && actual == expected);

  // Compares the values of two arrays with the same type and the same shape. Returns the
  // difference line, or null if all values are equal.
  private static string? CompareValues(string label, BundleEntry expected, BundleEntry actual,
                                       double rtol, double atol) {
    int different = 0;
    int first = -1;
    void Check(int index, bool equal) {
      if (!equal && different++ == 0) {
        first = index;
      }
    }

    int count = expected.Data.Length;
    bool floating = false;
    switch (expected.DType) {
      case DType.F64: {
          var (e, a) = ((double[])expected.Data, (double[])actual.Data);
          for (int i = 0; i < count; i++) Check(i, ValuesAreEqual(a[i], e[i], rtol, atol));
          floating = true;
          break;
        }
      case DType.F32: {
          // The conversion from f32 to double is exact.
          var (e, a) = ((float[])expected.Data, (float[])actual.Data);
          for (int i = 0; i < count; i++) Check(i, ValuesAreEqual(a[i], e[i], rtol, atol));
          floating = true;
          break;
        }
      case DType.I32: {
          var (e, a) = ((int[])expected.Data, (int[])actual.Data);
          for (int i = 0; i < count; i++) Check(i, a[i] == e[i]);
          break;
        }
      case DType.U8: {
          var (e, a) = ((byte[])expected.Data, (byte[])actual.Data);
          for (int i = 0; i < count; i++) Check(i, a[i] == e[i]);
          break;
        }
      case DType.I64: {
          var (e, a) = ((long[])expected.Data, (long[])actual.Data);
          for (int i = 0; i < count; i++) Check(i, a[i] == e[i]);
          break;
        }
      default:
        throw new InvalidOperationException(
            Invariant($"{label} has the unknown dtype {(uint)expected.DType}"));
    }
    if (different == 0) {
      return null;
    }

    // The element order is row-major.
    ulong row = (ulong)first / expected.Cols;
    ulong column = (ulong)first % expected.Cols;
    string tolerances = floating
        ? $" (rtol {CaseText.Number(rtol)}, atol {CaseText.Number(atol)})"
        : "";
    return Invariant($"{label}: {different} of {count} values differ. ") +
           Invariant($"The first difference is at index {first} (row {row}, column {column}): ") +
           $"expected {FormatValue(expected, first)}, actual {FormatValue(actual, first)}{tolerances}";
  }

  private static string FormatValue(BundleEntry entry, int index) => entry.DType switch {
    DType.F64 => CaseText.Number(((double[])entry.Data)[index]),
    DType.F32 => ((float[])entry.Data)[index].ToString("R", CultureInfo.InvariantCulture),
    DType.I32 => ((int[])entry.Data)[index].ToString(CultureInfo.InvariantCulture),
    DType.U8 => ((byte[])entry.Data)[index].ToString(CultureInfo.InvariantCulture),
    DType.I64 => ((long[])entry.Data)[index].ToString(CultureInfo.InvariantCulture),
    _ => "?",
  };
}
