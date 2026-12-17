// Example functions for points.
#include <string>

#include <Eigen/Core>
#include <gsp/eigen.h>
#include <gsp/gsp.h>

// example.transform_points: applies an affine transformation to points.
//   in:  P f64 n x 3. M f64 4 x 4, row-major. A point is the column vector (x, y, z, 1).
//   out: P f64 n x 3.
// This function computes the result directly in the output array: alloc_f64 returns the
// storage, and an Eigen::Map gives it a matrix interface.
GSP_FUNCTION("example.transform_points", in, out,
             gsp::input_points("P"),
             gsp::input("M", gsp::f64).shape(4, 4),
             gsp::output_points("P").rows_of("P")) {
  const auto points = in.f64("P", 3);
  const auto matrix = in.f64("M", 4);
  const auto P = gsp::map(points);
  const auto M = gsp::map(matrix);
  if (M(3, 0) != 0.0 || M(3, 1) != 0.0 || M(3, 2) != 0.0 || M(3, 3) != 1.0) {
    throw gsp::Error("M is not an affine transformation: its last row must be (0, 0, 0, 1)");
  }

  Eigen::Map<gsp::RowMatrix<double>> Q(out.alloc_f64("P", points.rows, 3), P.rows(), 3);
  // Each point is a row of P. Thus q = A * p + t becomes Q = P * A^T, plus t in each row.
  Q.noalias() = P * M.topLeftCorner<3, 3>().transpose();
  Q.rowwise() += M.topRightCorner<3, 1>().transpose();
}
