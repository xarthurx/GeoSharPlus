#nullable enable

using System;
using Grasshopper.Kernel;

namespace GspExample;

public sealed class GspExampleInfo : GH_AssemblyInfo {
  public override string Name => "GspExample";

  public override string Description => "Example components for GeoSharPlus.";

  public override Guid Id => new Guid("B60609CA-C4EB-4116-AD2A-8D8F4663CE3E");

  public override string AuthorName => "GeoSharPlus";

  public override string AuthorContact => string.Empty;
}
