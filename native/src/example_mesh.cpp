// Example functions for meshes.
//
// Each function has the same structure:
// 1. The signature declares the inputs and the outputs. The core validates each call
//    against it: the types, the shapes and each vertex index of a mesh.
// 2. Read the inputs from `in`.
// 3. Validate each condition that the signature cannot express, for example a range.
//    Throw gsp::Error to report a problem to the user of the plugin.
// 4. Compute the result.
// 5. Add the outputs to `out`.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <random>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <Eigen/Core>
#include <Eigen/Geometry>
#include <gsp/cache.h>
#include <gsp/eigen.h>
#include <gsp/gsp.h>

namespace {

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

using Adjacency = std::vector<std::vector<int32_t>>;

// Returns the sorted, unique face-edge neighbors of each vertex.
Adjacency make_vertex_adjacency(const gsp::MeshView& mesh) {
  Adjacency adjacency(mesh.V.rows);
  for_each_face_edge(mesh.F, [&adjacency](int32_t a, int32_t b) {
    adjacency[static_cast<size_t>(a)].push_back(b);
    adjacency[static_cast<size_t>(b)].push_back(a);
  });
  for (std::vector<int32_t>& neighbors : adjacency) {
    std::sort(neighbors.begin(), neighbors.end());
    neighbors.erase(std::unique(neighbors.begin(), neighbors.end()), neighbors.end());
  }
  return adjacency;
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
GSP_FUNCTION("example.mesh_centroid", in, out,
             gsp::input_mesh(),
             gsp::output("centroid", gsp::f64).shape(1, 3),
             gsp::output_scalar("area", gsp::f64)) {
  const gsp::MeshView mesh = gsp::read_mesh(in);
  const auto& V = mesh.V;
  const auto& F = mesh.F;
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
//   out: N f64 n x 3. A vertex with no defined normal gets NaN in all three values.
// This function shows the Eigen adapters: gsp::map reads without a copy, gsp::add writes.
GSP_FUNCTION("example.vertex_normals", in, out,
             gsp::input_mesh().triangles(),
             gsp::output_points("N").rows_of("V").any_value()) {
  const gsp::MeshView mesh = gsp::read_mesh(in);
  const auto V = gsp::map(mesh.V);
  const auto& F = mesh.F;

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
  size_t zero_sums = 0;
  size_t nonfinite_sums = 0;
  for (Eigen::Index v = 0; v < N.rows(); ++v) {
    // norm() is fast. Its squares overflow or underflow only for extreme sums, and then
    // stableNorm() computes the same length without them. stableNorm() for each vertex made
    // this function 35% slower.
    double length = N.row(v).norm();
    if (!std::isfinite(length) || length == 0.0) {
      length = N.row(v).stableNorm();
    }
    if (!std::isfinite(length)) {
      N.row(v).setConstant(std::numeric_limits<double>::quiet_NaN());
      ++nonfinite_sums;
    } else if (length == 0.0) {
      N.row(v).setConstant(std::numeric_limits<double>::quiet_NaN());
      ++zero_sums;
    } else {
      N.row(v) /= length;
    }
  }

  if (zero_sums == 1) {
    out.warn("3 N values are undefined at 1 vertex because its incident face-normal "
             "sum is zero.");
  } else if (zero_sums > 1) {
    out.warn(std::to_string(3 * zero_sums) + " N values are undefined at " +
             std::to_string(zero_sums) +
             " vertices because their incident face-normal sums are zero.");
  }
  if (nonfinite_sums == 1) {
    out.warn("3 N values are undefined at 1 vertex because its incident face-normal "
             "sum is nonfinite.");
  } else if (nonfinite_sums > 1) {
    out.warn(std::to_string(3 * nonfinite_sums) + " N values are undefined at " +
             std::to_string(nonfinite_sums) +
             " vertices because their incident face-normal sums are nonfinite.");
  }

  gsp::add(out, "N", N);
}

// example.vertex_adjacency: the neighbors of each vertex.
//   in:  V f64 n x 3. F i32 m x 3 or m x 4.
//   out: adjacency, a list of integer lists with one list for each vertex. List v has the
//        vertices that share a face edge with vertex v, sorted and without duplicates.
// The diagonals of a quad are not edges.
GSP_FUNCTION("example.vertex_adjacency", in, out,
             gsp::input_mesh(),
             gsp::output_ragged("adjacency").rows_of("V").index_of("V")) {
  const gsp::MeshView mesh = gsp::read_mesh(in);
  const Adjacency adjacency = make_vertex_adjacency(mesh);
  std::vector<bool> referenced(mesh.V.rows, false);
  for (size_t face = 0; face < mesh.F.rows; ++face) {
    for (size_t column = 0; column < mesh.F.cols; ++column) {
      referenced[static_cast<size_t>(mesh.F(face, column))] = true;
    }
  }
  const size_t unused = static_cast<size_t>(
      std::count(referenced.begin(), referenced.end(), false));
  if (unused == 1) {
    out.warn("1 vertex has no incident face; its adjacency list is empty.");
  } else if (unused > 1) {
    out.warn(std::to_string(unused) +
             " vertices have no incident face; their adjacency lists are empty.");
  }
  out.add_ragged_i32("adjacency", adjacency);
}

// example.mesh_summary: a one-line description of a mesh, and a test for a closed surface.
//   in:  V f64 n x 3. F i32 m x 3 or m x 4. label string, optional. The default is "mesh".
//   out: summary string, "<label>: <n> vertices, <m> faces". is_closed bool.
// A mesh is closed if it has one edge or more and each edge belongs to exactly two faces.
GSP_FUNCTION("example.mesh_summary", in, out,
             gsp::input_mesh(),
             gsp::input_string("label").optional(),
             gsp::output_string("summary"),
             gsp::output_bool("is_closed")) {
  const gsp::MeshView mesh = gsp::read_mesh(in);
  const auto& V = mesh.V;
  const auto& F = mesh.F;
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

// example.smooth_scalar: one iteration replaces the value of each vertex by the mean of
// the values of its neighbors. A vertex with no neighbor keeps its value.
//   in:  V f64 n x 3. F i32 m x 3 or m x 4. S f64 n x 1. iterations i32 scalar, optional.
//        The default is 1.
//   out: S f64 n x 1.
// This function shows a cache. The neighbors depend only on F and on the vertex count, so
// the key of the cache has these two inputs. A second call with the same mesh and other
// values does not compute the neighbors again.
GSP_FUNCTION("example.smooth_scalar", in, out,
             gsp::input_mesh(),
             gsp::input("S", gsp::f64).cols(1).rows_of("V"),
             // This caps work at 1,000 passes; at 100,000 vertices, that is 100 million updates.
             // Two value buffers use about 1.6 MB at 100,000 vertices, plus cached adjacency.
             gsp::input_scalar("iterations", gsp::i32).range(0, 1000).optional(),
             gsp::output("S", gsp::f64).cols(1).rows_of("V")) {
  const gsp::MeshView mesh = gsp::read_mesh(in);
  const auto values = in.f64("S", 1);
  const int32_t iterations = in.scalar_or<int32_t>("iterations", 1);

  static gsp::Cache<Adjacency> adjacency_cache;
  gsp::CacheKey key;
  key.add(mesh.F).add_value(mesh.vertex_count());
  const std::shared_ptr<const Adjacency> adjacency =
      adjacency_cache.get_or_make(key, [&mesh] { return make_vertex_adjacency(mesh); });

  std::vector<double> current(values.span().begin(), values.span().end());
  std::vector<double> next(current.size());
  for (int32_t iteration = 0; iteration < iterations; ++iteration) {
    next = current;
    for (size_t vertex = 0; vertex < current.size(); ++vertex) {
      const std::vector<int32_t>& neighbors = (*adjacency)[vertex];
      if (neighbors.empty()) {
        continue;
      }
      double scale = 0.0;
      for (int32_t neighbor : neighbors) {
        scale = std::max(scale, std::abs(current[static_cast<size_t>(neighbor)]));
      }
      if (scale == 0.0) {
        next[vertex] = 0.0;
        continue;
      }
      double scaled_sum = 0.0;
      for (int32_t neighbor : neighbors) {
        scaled_sum += current[static_cast<size_t>(neighbor)] / scale;
      }
      const double scaled_mean = std::clamp(
          scaled_sum / static_cast<double>(neighbors.size()), -1.0, 1.0);
      next[vertex] = scaled_mean * scale;
    }
    current.swap(next);
  }
  out.add_f64("S", current.data(), current.size(), 1);
}

// example.sample_points: random points on the surface of a triangle mesh. The probability
// of a face is in proportion to its area.
//   in:  V f64 n x 3. F i32 m x 3. count i32 scalar. seed i64 scalar.
//   out: P f64 count x 3. face i32 count x 1: the face of each point.
// This function shows a seed. Each call makes a new generator from the seed, so the same
// input gives the same output. The function converts the values of the generator with its
// own arithmetic: the distributions of the standard library give different numbers on
// different platforms.
GSP_FUNCTION("example.sample_points", in, out,
             gsp::input_mesh().triangles(),
             // The two output arrays use 28 MB at this limit, before bundle copies.
             // This limit also caps sample generation at one million points per call.
             gsp::input_scalar("count", gsp::i32).range(0, 1000000),
             gsp::input_scalar("seed", gsp::i64).any_value(),
             gsp::output_points("P"),
             gsp::output("face", gsp::i32).cols(1).rows_of("P").index_of("F")) {
  const gsp::MeshView mesh = gsp::read_mesh(in);
  const int32_t count = in.scalar<int32_t>("count");
  if (count == 0) {
    out.add_f64("P", nullptr, 0, 3);
    out.add_i32("face", nullptr, 0, 1);
    return;
  }
  const int64_t seed = in.scalar<int64_t>("seed");

  // area_to[f] is the area of the faces 0 to f. A face with the area 0 has the value of
  // the face before it.
  std::vector<double> area_to(mesh.F.rows);
  double total_area = 0.0;
  size_t last_positive_face = 0;
  for (size_t face = 0; face < mesh.F.rows; ++face) {
    const auto a = mesh.V.row(static_cast<size_t>(mesh.F(face, 0)));
    const auto b = mesh.V.row(static_cast<size_t>(mesh.F(face, 1)));
    const auto c = mesh.V.row(static_cast<size_t>(mesh.F(face, 2)));
    const auto cross = triangle_cross(a, b, c);
    const double area = 0.5 * std::hypot(cross[0], cross[1], cross[2]);
    if (!std::isfinite(area)) {
      throw gsp::Error("face " + std::to_string(face) + " has a nonfinite area " +
                       std::to_string(area));
    }
    total_area += area;
    if (!std::isfinite(total_area)) {
      throw gsp::Error("total mesh area became nonfinite at face " + std::to_string(face) +
                       " with area " + std::to_string(area) + "; total is " +
                       std::to_string(total_area));
    }
    area_to[face] = total_area;
    if (area > 0.0) {
      last_positive_face = face;
    }
  }
  if (total_area == 0.0) {
    throw gsp::Error("the mesh surface area is 0, but count is " + std::to_string(count));
  }

  const size_t sample_count = static_cast<size_t>(count);
  std::vector<double> points(3 * sample_count);
  std::vector<int32_t> sampled_faces(sample_count);
  std::mt19937_64 generator(static_cast<std::mt19937_64::result_type>(seed));
  // A number from 0 to 1, without 1, from the first 53 bits of the generator.
  const auto unit_random = [&generator]() {
    return static_cast<double>(generator() >> 11) * 0x1.0p-53;
  };

  for (size_t sample = 0; sample < sample_count; ++sample) {
    // The first face whose area_to is larger than the target has an area larger than 0.
    // A binary search finds it. If rounding makes the target equal to the total area, no
    // face is larger: the last face with an area is then the result.
    const double target = unit_random() * total_area;
    const auto found = std::upper_bound(area_to.begin(), area_to.end(), target);
    const size_t selected_face =
        found == area_to.end() ? last_positive_face : static_cast<size_t>(found - area_to.begin());

    const double root = std::sqrt(unit_random());
    const double second = unit_random();
    const double wa = 1.0 - root;
    const double wb = root * (1.0 - second);
    const double wc = root * second;
    const auto a = mesh.V.row(static_cast<size_t>(mesh.F(selected_face, 0)));
    const auto b = mesh.V.row(static_cast<size_t>(mesh.F(selected_face, 1)));
    const auto c = mesh.V.row(static_cast<size_t>(mesh.F(selected_face, 2)));
    for (size_t axis = 0; axis < 3; ++axis) {
      points[3 * sample + axis] = wa * a[axis] + wb * b[axis] + wc * c[axis];
    }
    sampled_faces[sample] = static_cast<int32_t>(selected_face);
  }

  out.add_f64("P", points.data(), sample_count, 3);
  out.add_i32("face", sampled_faces.data(), sample_count, 1);
}
