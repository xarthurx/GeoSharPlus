#nullable enable
// GeoSharPlus core: the changed inputs that the check BadInputDoesNotCrash sends.
using System;
using System.Collections.Generic;
using static System.FormattableString;

namespace Gsp;

// One changed input. Input is null for the change "no input bundle": the call sends 0 bytes.
internal readonly record struct InputMutation(string Description, Bundle? Input) {
  public byte[] ToBytes() => Input is null ? Array.Empty<byte>() : Input.ToBytes();
}

internal static class InputMutations {
  public const string NoInputBundle = "no input bundle";

  // Returns the changed inputs for one input bundle. The list depends only on the bundle,
  // and its order is fixed. Each change replaces one entry. The other entries stay as they
  // are, in the same order. A change never writes to an array of the input bundle.
  public static IReadOnlyList<InputMutation> For(Bundle input) {
    ArgumentNullException.ThrowIfNull(input);
    var entries = new List<BundleEntry>(input.Entries);
    var mutations = new List<InputMutation> { new(NoInputBundle, null) };
    for (int index = 0; index < entries.Count; index++) {
      AddEntryMutations(mutations, entries, index);
    }
    return mutations;
  }

  private static void AddEntryMutations(List<InputMutation> mutations, List<BundleEntry> entries,
                                        int index) {
    BundleEntry entry = entries[index];
    string typeName = Bundle.DTypeName(entry.DType);
    int length = entry.Data.Length;

    // Adds one change. A null array removes the entry.
    void Add(string description, DType dtype, Array? data, ulong rows) {
      var bundle = new Bundle();
      for (int i = 0; i < entries.Count; i++) {
        BundleEntry other = entries[i];
        if (i != index) {
          bundle.AddEntry(other.Name, other.DType, other.Data, other.Rows, other.Cols);
        } else if (data is not null) {
          bundle.AddEntry(entry.Name, dtype, data, rows, entry.Cols);
        }
      }
      mutations.Add(new InputMutation(CaseText.Quote(entry.Name) + ": " + description, bundle));
    }

    // Adds one change of the values. The change gets a copy of the array.
    void AddValues<T>(string description, Action<T[]> change) {
      var copy = (T[])entry.Data.Clone();
      change(copy);
      Add(description, entry.DType, copy, entry.Rows);
    }

    Add("the entry is removed", entry.DType, null, 0);
    Add("the array has 0 rows", entry.DType, Bundle.CreateArray(entry.DType, 0), 0);
    if (entry.Rows >= 2) {
      ulong half = entry.Rows / 2;
      int count = checked((int)(half * entry.Cols));
      Array firstRows = Bundle.CreateArray(entry.DType, count);
      Array.Copy(entry.Data, firstRows, count);
      Add(Invariant($"the array has only the first {half} of its {entry.Rows} rows"),
          entry.DType, firstRows, half);
    }
    DType otherType = entry.DType == DType.F64 ? DType.I32 : DType.F64;
    Add($"the type is {Bundle.DTypeName(otherType)} in place of {typeName}, and all values are 0",
        otherType, Bundle.CreateArray(otherType, length), entry.Rows);

    if (entry.DType == DType.I32 && length > 1) {
      AddValues<int>("all values are -1", v => Array.Fill(v, -1));
      AddValues<int>("all values are 2147483647", v => Array.Fill(v, int.MaxValue));
      AddValues<int>("the first value is -1", v => v[0] = -1);
      AddValues<int>("the first value is 2147483647", v => v[0] = int.MaxValue);
      AddValues<int>("the last value is -1", v => v[^1] = -1);
      AddValues<int>("the last value is 2147483647", v => v[^1] = int.MaxValue);
      AddValues<int>("each value is 1 larger", v => {
        for (int i = 0; i < v.Length; i++) {
          v[i] = unchecked(v[i] + 1);
        }
      });
    } else if (entry.DType == DType.I32 && length == 1) {
      // A scalar can be a size. The value 2147483647 can cause a very large allocation.
      AddValues<int>("the value is -1", v => v[0] = -1);
      AddValues<int>("the value is 0", v => v[0] = 0);
      AddValues<int>("the value is 1 larger", v => v[0] = unchecked(v[0] + 1));
    } else if (entry.DType == DType.F64 && length >= 1) {
      AddValues<double>("all values are NaN", v => Array.Fill(v, double.NaN));
      AddValues<double>("all values are +Infinity", v => Array.Fill(v, double.PositiveInfinity));
      AddValues<double>("all values are 0", v => Array.Fill(v, 0.0));
      AddValues<double>("the first value is NaN", v => v[0] = double.NaN);
    } else if (entry.DType == DType.F32 && length >= 1) {
      AddValues<float>("all values are NaN", v => Array.Fill(v, float.NaN));
      AddValues<float>("all values are +Infinity", v => Array.Fill(v, float.PositiveInfinity));
      AddValues<float>("all values are 0", v => Array.Fill(v, 0.0f));
      AddValues<float>("the first value is NaN", v => v[0] = float.NaN);
    }
  }
}
