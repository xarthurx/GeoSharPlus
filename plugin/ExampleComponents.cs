#nullable enable

using System;
using System.Collections.Generic;
using Grasshopper.Kernel;
using Grasshopper.Kernel.Data;
using Grasshopper.Kernel.Types;
using Gsp;
using Rhino.Geometry;

namespace GspExample;

// The components of the example plugin. Each Solve method has the same structure: read the
// inputs, build a Bundle, call the native function by name, and set the outputs.
// GspComponent shows a GspException as an error on the component.

public sealed class MeshCentroidComponent : GspComponent {
  public MeshCentroidComponent()
      : base("Mesh Centroid", "Centroid", "Find the area-weighted mesh centroid and area.", "GSP", "Examples") {
  }

  public override Guid ComponentGuid => new Guid("2EAEE2D5-CCB0-4F37-B505-EF4C44342CC6");

  protected override void RegisterInputParams(GH_InputParamManager pManager) {
    pManager.AddMeshParameter("Mesh", "M", "Input mesh.", GH_ParamAccess.item);
  }

  protected override void RegisterOutputParams(GH_OutputParamManager pManager) {
    pManager.AddPointParameter("Centroid", "C", "Area-weighted centroid.", GH_ParamAccess.item);
    pManager.AddNumberParameter("Area", "A", "Surface area.", GH_ParamAccess.item);
  }

  protected override void Solve(IGH_DataAccess da) {
    Mesh mesh = new Mesh();
    if (!da.GetData(0, ref mesh)) return;
    Bundle output = Native.Call("example.mesh_centroid", new Bundle().AddMesh(mesh));
    da.SetData(0, output.GetPoint("centroid"));
    da.SetData(1, output.GetDouble("area"));
  }
}

public sealed class VertexNormalsComponent : GspComponent {
  public VertexNormalsComponent()
      : base("Vertex Normals", "Normals", "Compute area-weighted vertex normals.", "GSP", "Examples") {
  }

  public override Guid ComponentGuid => new Guid("3A7F47AB-E6D6-492D-B55C-168461F65B50");

  protected override void RegisterInputParams(GH_InputParamManager pManager) {
    pManager.AddMeshParameter("Mesh", "M", "Input mesh.", GH_ParamAccess.item);
  }

  protected override void RegisterOutputParams(GH_OutputParamManager pManager) {
    pManager.AddVectorParameter("Normals", "N", "One normal for each vertex.", GH_ParamAccess.list);
  }

  protected override void Solve(IGH_DataAccess da) {
    Mesh mesh = new Mesh();
    if (!da.GetData(0, ref mesh)) return;
    Bundle input = new Bundle().AddMesh(mesh, faces: MeshFaces.Triangles);
    Bundle output = Native.Call("example.vertex_normals", input);
    da.SetDataList(0, output.GetVectors("N"));
  }
}

public sealed class VertexAdjacencyComponent : GspComponent {
  public VertexAdjacencyComponent()
      : base("Vertex Adjacency", "Adjacency", "List face-edge neighbors for each vertex.", "GSP", "Examples") {
  }

  public override Guid ComponentGuid => new Guid("4D5D6C7F-7862-440A-944E-01879A8BAB1C");

  protected override void RegisterInputParams(GH_InputParamManager pManager) {
    pManager.AddMeshParameter("Mesh", "M", "Input mesh.", GH_ParamAccess.item);
  }

  protected override void RegisterOutputParams(GH_OutputParamManager pManager) {
    pManager.AddIntegerParameter("Adjacency", "A", "Neighbor indices by vertex.", GH_ParamAccess.tree);
  }

  protected override void Solve(IGH_DataAccess da) {
    Mesh mesh = new Mesh();
    if (!da.GetData(0, ref mesh)) return;
    var input = new Bundle().AddMesh(mesh);
    int[][] adjacency = Native.Call("example.vertex_adjacency", input).GetRaggedInts("adjacency");
    var tree = new GH_Structure<GH_Integer>();
    for (int i = 0; i < adjacency.Length; i++) {
      var path = new GH_Path(i);
      tree.EnsurePath(path);
      foreach (int vertex in adjacency[i]) tree.Append(new GH_Integer(vertex), path);
    }
    da.SetDataTree(0, tree);
  }
}

public sealed class SmoothScalarComponent : GspComponent {
  public SmoothScalarComponent()
      : base("Smooth Scalar", "Smooth", "Average a scalar field over face-edge neighbors.", "GSP", "Examples") {
  }

  public override Guid ComponentGuid => new Guid("CA9FC61C-7905-4C2D-9906-A58B00FD9B8D");

  protected override void RegisterInputParams(GH_InputParamManager pManager) {
    pManager.AddMeshParameter("Mesh", "M", "Input mesh.", GH_ParamAccess.item);
    pManager.AddNumberParameter("Values", "S", "One scalar value for each vertex.", GH_ParamAccess.list);
    pManager.AddIntegerParameter("Iterations", "I", "Number of smoothing steps. Default is 1.", GH_ParamAccess.item);
    pManager[2].Optional = true;
  }

  protected override void RegisterOutputParams(GH_OutputParamManager pManager) {
    pManager.AddNumberParameter("Values", "S", "Smoothed scalar values.", GH_ParamAccess.list);
  }

  protected override void Solve(IGH_DataAccess da) {
    Mesh mesh = new Mesh();
    var values = new List<double>();
    if (!da.GetData(0, ref mesh) || !da.GetDataList(1, values)) return;
    int iterations = 1;
    bool hasIterations = da.GetData(2, ref iterations);
    var input = new Bundle().AddMesh(mesh).Add("S", values.ToArray());
    if (hasIterations) input.Add("iterations", iterations);
    double[] smoothed = Native.Call("example.smooth_scalar", input).GetDoubles("S", 1);
    da.SetDataList(0, smoothed);
  }
}

public sealed class SamplePointsComponent : GspComponent {
  public SamplePointsComponent()
      : base("Sample Points", "Sample", "Sample points on a mesh surface.", "GSP", "Examples") {
  }

  public override Guid ComponentGuid => new Guid("A36E34E4-15B9-48D5-AE84-F2F14BAA477D");

  protected override void RegisterInputParams(GH_InputParamManager pManager) {
    pManager.AddMeshParameter("Mesh", "M", "Input triangle mesh.", GH_ParamAccess.item);
    pManager.AddIntegerParameter("Count", "N", "Number of points to sample.", GH_ParamAccess.item);
    pManager.AddIntegerParameter("Seed", "S", "Seed for the random generator.", GH_ParamAccess.item);
  }

  protected override void RegisterOutputParams(GH_OutputParamManager pManager) {
    pManager.AddPointParameter("Points", "P", "Sampled surface points.", GH_ParamAccess.list);
    pManager.AddIntegerParameter("Face Indices", "F", "Index of the triangle for each point.", GH_ParamAccess.list);
  }

  protected override void Solve(IGH_DataAccess da) {
    Mesh mesh = new Mesh();
    int count = 0;
    int seed = 0;
    if (!da.GetData(0, ref mesh) || !da.GetData(1, ref count) || !da.GetData(2, ref seed)) return;
    var input = new Bundle().AddMesh(mesh, faces: MeshFaces.Triangles)
        .Add("count", count)
        .Add("seed", (long)seed);
    Bundle output = Native.Call("example.sample_points", input);
    da.SetDataList(0, output.GetPoints("P"));
    da.SetDataList(1, output.GetInts("face", 1));
  }
}

public sealed class TransformPointsComponent : GspComponent {
  public TransformPointsComponent()
      : base("Transform Points", "Transform", "Apply a transformation to points.", "GSP", "Examples") {
  }

  public override Guid ComponentGuid => new Guid("326CE6E7-B6FD-4E97-B318-AD6070E35E1D");

  protected override void RegisterInputParams(GH_InputParamManager pManager) {
    pManager.AddPointParameter("Points", "P", "Input points.", GH_ParamAccess.list);
    pManager.AddTransformParameter("Transformation", "T", "Input transformation.", GH_ParamAccess.item);
  }

  protected override void RegisterOutputParams(GH_OutputParamManager pManager) {
    pManager.AddPointParameter("Points", "P", "Transformed points.", GH_ParamAccess.list);
  }

  protected override void Solve(IGH_DataAccess da) {
    var points = new List<Point3d>();
    Transform transform = Transform.Unset;
    if (!da.GetDataList(0, points) || !da.GetData(1, ref transform)) return;
    var input = new Bundle().AddPoints("P", points).AddTransform("M", transform);
    da.SetDataList(0, Native.Call("example.transform_points", input).GetPoints("P"));
  }
}

public sealed class MeshSummaryComponent : GspComponent {
  public MeshSummaryComponent()
      : base("Mesh Summary", "Summary", "Describe a mesh and test if it is closed.", "GSP", "Examples") {
  }

  public override Guid ComponentGuid => new Guid("B409FB37-7006-42DC-9A86-78B3A6F8EBB2");

  protected override void RegisterInputParams(GH_InputParamManager pManager) {
    pManager.AddMeshParameter("Mesh", "M", "Input mesh.", GH_ParamAccess.item);
    pManager.AddTextParameter("Label", "L", "Optional text label.", GH_ParamAccess.item);
    pManager[1].Optional = true;
  }

  protected override void RegisterOutputParams(GH_OutputParamManager pManager) {
    pManager.AddTextParameter("Summary", "S", "Mesh summary.", GH_ParamAccess.item);
    pManager.AddBooleanParameter("Is Closed", "C", "True when every edge has two faces.", GH_ParamAccess.item);
  }

  protected override void Solve(IGH_DataAccess da) {
    Mesh mesh = new Mesh();
    if (!da.GetData(0, ref mesh)) return;
    string label = string.Empty;
    bool hasLabel = da.GetData(1, ref label);
    var input = new Bundle().AddMesh(mesh);
    if (hasLabel) input.Add("label", label);
    Bundle output = Native.Call("example.mesh_summary", input);
    da.SetData(0, output.GetString("summary"));
    da.SetData(1, output.GetBool("is_closed"));
  }
}
