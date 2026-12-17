// Example functions for meshes.
//
// Each function has the same structure:
// 1. Read the inputs from `in`. Give the column count that the function expects.
// 2. Validate each index and each value before you use it.
// 3. Compute the result.
// 4. Add the outputs to `out`.
// Throw gsp::Error to report a problem to the user of the plugin.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <Eigen/Core>
#include <Eigen/Geometry>
#include <gsp/eigen.h>
#include <gsp/gsp.h>

namespace {

// Throws gsp::Error if a face has a vertex index that is not in the mesh.
void check_face_indices(const gsp::ArrayView<int32_t>& F, size_t vertex_count) {
  for (size_t f = 0; f < F.rows; ++f) {
    for (size_t k = 0; k < F.cols; ++k) {
      const int32_t v = F(f, k);
      if (v < 0 || static_cast<size_t>(v) >= vertex_count) {
        throw gsp::Error("face " + std::to_string(f) + " has the vertex index " +
                         std::to_string(v) + ", but the mesh has " +
                         std::to_string(vertex_count) + " vertices");
      }
    }
  }
}

// Reads the faces "F" of a triangle mesh (3 columns) or a quad mesh (4 columns).
gsp::ArrayView<int32_t> read_faces(const gsp::Reader& in, size_t vertex_count) {
  const auto F = in.i32("F");
  if (F.cols != 3 && F.cols != 4) {
    throw gsp::Error("F must have 3 or 4 columns, but it has " + std::to_string(F.cols));
  }
  check_face_indices(F, vertex_count);
  return F;
}

// Calls visit(a, b) for each edge of each face. The face (a, b, c, d) has the edges
// ab, bc, cd and da. An edge from a vertex to itself does not count: a quad mesh can
// store a triangle as (a, b, c, c).
template <class Visit>
void for_each_face_edge(const gsp::ArrayView<int32_t>& F, Visit visit) {
  for (size_t f = 0; f < F.rows; ++f) {
    for (size_t k = 0; k < F.cols; ++k) {
      const int32_t a = F(f, k);
      const int32_t b = F(f, (k + 1) % F.cols);
      if (a != b) {
        visit(a, b);
      }
    }
  }
}

// Returns (b - a) x (c - a). The length of this vector is two times the triangle area.
std::array<double, 3> triangle_cross(std::span<const double> a,
                                     std::span<const double> b,
                                     std::span<const double> c) {
  const double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
  const double v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
  return {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
}

}  // namespace

// example.mesh_centroid: the area and the area-weighted centroid of a mesh surface.
//   in:  V f64 n x 3. F i32 m x 3 or m x 4.
//   out: centroid f64 1 x 3. area f64 scalar.
// A quad (a, b, c, d) counts as the triangles (a, b, c) and (a, c, d). If the area is 0,
// the centroid is the mean of the vertices.
GSP_FUNCTION("example.mesh_centroid", in, out) {
  const auto V = in.f64("V", 3);
  const auto F = read_faces(in, V.rows);
  if (F.rows == 0) {
    throw gsp::Error("the mesh has no faces");
  }

  double area = 0.0;
  std::array<double, 3> centroid = {0.0, 0.0, 0.0};
  for (size_t f = 0; f < F.rows; ++f) {
    const auto a = V.row(F(f, 0));
    for (size_t k = 1; k + 1 < F.cols; ++k) {
      const auto b = V.row(F(f, k));
      const auto c = V.row(F(f, k + 1));
      const auto n = triangle_cross(a, b, c);
      const double triangle_area = 0.5 * std::hypot(n[0], n[1], n[2]);
      area += triangle_area;
      for (size_t i = 0; i < 3; ++i) {
        centroid[i] += triangle_area * (a[i] + b[i] + c[i]) / 3.0;
      }
    }
  }

  if (area > 0.0) {
    for (double& x : centroid) {
      x /= area;
    }
  } else {
    // All faces are degenerate. Use the mean of the vertices.
    centroid = {0.0, 0.0, 0.0};
    for (size_t v = 0; v < V.rows; ++v) {
      for (size_t i = 0; i < 3; ++i) {
        centroid[i] += V(v, i);
      }
    }
    for (double& x : centroid) {
      x /= static_cast<double>(V.rows);
    }
  }

  out.add_f64("centroid", centroid.data(), 1, 3);
  out.add_scalar("area", area);
}

// example.vertex_normals: area-weighted unit normals at the vertices of a triangle mesh.
//   in:  V f64 n x 3. F i32 m x 3.
//   out: N f64 n x 3. A vertex with no faces, or with a normal sum of zero, gets (0, 0, 0).
// This function shows the Eigen adapters: gsp::map reads without a copy, gsp::add writes.
GSP_FUNCTION("example.vertex_normals", in, out) {
  const auto V = gsp::map(in.f64("V", 3));
  const auto F = in.i32("F", 3);
  check_face_indices(F, static_cast<size_t>(V.rows()));

  gsp::RowMatrix<double> N = gsp::RowMatrix<double>::Zero(V.rows(), 3);
  for (size_t f = 0; f < F.rows; ++f) {
    const Eigen::RowVector3d a = V.row(F(f, 0));
    const Eigen::RowVector3d b = V.row(F(f, 1));
    const Eigen::RowVector3d c = V.row(F(f, 2));
    // The length of the cross product is two times the triangle area. The sum of the
    // cross products is thus area-weighted.
    const Eigen::RowVector3d normal = (b - a).cross(c - a);
    for (size_t k = 0; k < 3; ++k) {
      N.row(F(f, k)) += normal;
    }
  }
  for (Eigen::Index v = 0; v < N.rows(); ++v) {
    const double length = N.row(v).norm();
    if (length > 0.0) {
      N.row(v) /= length;
    }
  }

  gsp::add(out, "N", N);
}

// example.vertex_adjacency: the neighbors of each vertex.
//   in:  F i32 m x 3 or m x 4. vertex_count i32 scalar.
//   out: adjacency, a list of integer lists with one list for each vertex. List v has the
//        vertices that share a face edge with vertex v, sorted and without duplicates.
// The diagonals of a quad are not edges.
GSP_FUNCTION("example.vertex_adjacency", in, out) {
  const int32_t vertex_count = in.scalar<int32_t>("vertex_count");
  if (vertex_count < 0) {
    throw gsp::Error("vertex_count must be 0 or more, but it is " + std::to_string(vertex_count));
  }
  const auto F = read_faces(in, static_cast<size_t>(vertex_count));

  std::vector<std::vector<int32_t>> adjacency(static_cast<size_t>(vertex_count));
  for_each_face_edge(F, [&adjacency](int32_t a, int32_t b) {
    adjacency[a].push_back(b);
    adjacency[b].push_back(a);
  });
  for (std::vector<int32_t>& neighbors : adjacency) {
    std::sort(neighbors.begin(), neighbors.end());
    neighbors.erase(std::unique(neighbors.begin(), neighbors.end()), neighbors.end());
  }

  out.add_ragged_i32("adjacency", adjacency);
}

// example.mesh_summary: a one-line description of a mesh, and a test for a closed surface.
//   in:  V f64 n x 3. F i32 m x 3 or m x 4. label string, optional. The default is "mesh".
//   out: summary string, "<label>: <n> vertices, <m> faces". is_closed bool.
// A mesh is closed if it has one edge or more and each edge belongs to exactly two faces.
GSP_FUNCTION("example.mesh_summary", in, out) {
  const auto V = in.f64("V", 3);
  const auto F = read_faces(in, V.rows);
  const std::string label = in.has("label") ? in.str("label") : "mesh";

  // Count the faces at each edge. The key of an edge is (smaller index, larger index).
  std::map<std::pair<int32_t, int32_t>, int> face_count;
  for_each_face_edge(F, [&face_count](int32_t a, int32_t b) {
    ++face_count[{std::min(a, b), std::max(a, b)}];
  });
  const bool is_closed =
      !face_count.empty() && std::all_of(face_count.begin(), face_count.end(),
                                         [](const auto& edge) { return edge.second == 2; });

  out.add_str("summary", label + ": " + std::to_string(V.rows) + " vertices, " +
                             std::to_string(F.rows) + " faces");
  out.add_scalar("is_closed", is_closed);
}
