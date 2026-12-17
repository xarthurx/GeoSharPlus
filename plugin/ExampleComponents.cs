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
    var input = new Bundle().AddMesh(mesh).Add("vertex_count", mesh.Vertices.Count);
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
