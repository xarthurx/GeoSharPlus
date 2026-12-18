#nullable enable

using System;
using Grasshopper.Kernel;

namespace GspExample;

// The data of the plugin that Grasshopper shows. The Rhino test fails if the name, the
// identifier or the version is empty.
public sealed class GspExampleInfo : GH_AssemblyInfo {
  public override string Name => "GspExample";

  // The version of the project file, for example "2.0.0".
  public override string Version =>
      typeof(GspExampleInfo).Assembly.GetName().Version?.ToString(3) ?? string.Empty;

  public override string AssemblyVersion => Version;

  public override string Description => "Example components for GeoSharPlus.";

  public override Guid Id => new Guid("B60609CA-C4EB-4116-AD2A-8D8F4663CE3E");

  public override string AuthorName => "GeoSharPlus";

  public override string AuthorContact => string.Empty;
}
