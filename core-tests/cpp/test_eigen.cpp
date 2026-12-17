// Tests of the Eigen adapters in gsp/eigen.h: map, to_eigen and add.
#include <cstdint>
#include <string>
#include <vector>

#include <Eigen/Core>

#include "check.h"
#include "gsp/eigen.h"
#include "gsp/gsp.h"
#include "support.h"

using support::Bytes;

namespace {

// A bundle with the 2 x 3 arrays "A" (f64: 1 to 6) and "I" (i32: 10 to 60), the
// 3 x 1 array "column", the 1 x 3 array "row" and the 0 x 3 array "empty".
Bytes input_bundle() {
  gsp::Writer writer;
  const double a[6] = {1, 2, 3, 4, 5, 6};
  const int32_t i[6] = {10, 20, 30, 40, 50, 60};
  const double x[3] = {7, 8, 9};
  writer.add_f64("A", a, 2, 3);
  writer.add_i32("I", i, 2, 3);
  writer.add_f64("column", x, 3, 1);
  writer.add_f64("row", x, 1, 3);
  writer.add_f64("empty", nullptr, 0, 3);
  return writer.to_bytes();
}

template <class T>
std::vector<T> to_vector(const gsp::ArrayView<T>& view) {
  const auto span = view.span();
  return std::vector<T>(span.begin(), span.end());
}

}  // namespace

// test.transpose uses the adapters in a function: out.B is the transpose of in.A.
GSP_FUNCTION("test.transpose", in, out,
             gsp::input("A", gsp::f64),
             gsp::output("B", gsp::f64)) {
  const auto A = gsp::map(in.f64("A"));
  gsp::add(out, "B", A.transpose());
}

GSP_FUNCTION("test.mesh_eigen_roundtrip", in, out,
             gsp::input_mesh("input"),
             gsp::output_mesh("output")) {
  const gsp::MeshView mesh = gsp::read_mesh(in, "input");
  const Eigen::MatrixXd vertices = gsp::to_eigen<Eigen::MatrixXd>(mesh.V);
  const gsp::RowMatrix<int32_t> faces = gsp::to_eigen<gsp::RowMatrix<int32_t>>(mesh.F);
  gsp::add_mesh(out, vertices, faces, "output");
}

TEST_CASE("eigen.map_is_a_view_without_a_copy") {
  const Bytes bundle = input_bundle();
  const gsp::Reader reader(bundle.data(), bundle.size());

  const auto view = reader.f64("A", 3);
  const auto A = gsp::map(view);
  CHECK(A.data() == view.data);
  CHECK_EQ(A.rows(), 2);
  CHECK_EQ(A.cols(), 3);
  CHECK_EQ(A(0, 0), 1.0);
  CHECK_EQ(A(0, 2), 3.0);
  CHECK_EQ(A(1, 0), 4.0);
  CHECK_EQ(A(1, 2), 6.0);
  CHECK_EQ(A.sum(), 21.0);
  CHECK_EQ(A.row(1).sum(), 15.0);
  CHECK_EQ(A.col(1).sum(), 7.0);

  const auto I = gsp::map(reader.i32("I", 3));
  CHECK_EQ(I.rows(), 2);
  CHECK_EQ(I(1, 1), 50);
  CHECK_EQ(I.sum(), 210);

  const auto empty = gsp::map(reader.f64("empty", 3));
  CHECK_EQ(empty.rows(), 0);
  CHECK_EQ(empty.cols(), 3);
  CHECK_EQ(empty.sum(), 0.0);

  // A default view has no data.
  const auto none = gsp::map(gsp::ArrayView<double>());
  CHECK_EQ(none.size(), 0);

  // A count that the index type of Eigen cannot hold is an error.
  gsp::ArrayView<double> huge;
  huge.rows = ~size_t{0};
  CHECK_THROWS(gsp::map(huge), gsp::BadInput, "too large for Eigen");
}

TEST_CASE("eigen.to_eigen_copies_into_each_dense_type") {
  const Bytes bundle = input_bundle();
  const gsp::Reader reader(bundle.data(), bundle.size());
  const auto view = reader.f64("A", 3);

  // A column-major matrix: the elements have the same indices and a different order.
  const Eigen::MatrixXd A = gsp::to_eigen<Eigen::MatrixXd>(view);
  CHECK(A.data() != view.data);
  CHECK(A.rows() == 2 && A.cols() == 3);
  CHECK(A(0, 1) == 2.0 && A(1, 0) == 4.0 && A(1, 2) == 6.0);
  CHECK(A.data()[1] == 4.0 && A.data()[2] == 2.0);

  // A row-major matrix and an array.
  const gsp::RowMatrix<double> R = gsp::to_eigen<gsp::RowMatrix<double>>(view);
  CHECK(R.data() != view.data && R.data()[1] == 2.0 && R(1, 0) == 4.0);
  const Eigen::ArrayXXd array = gsp::to_eigen<Eigen::ArrayXXd>(view);
  CHECK(array.rows() == 2 && array(1, 1) == 5.0);

  // i32 to int, and conversions of the scalar type.
  const Eigen::MatrixXi I = gsp::to_eigen<Eigen::MatrixXi>(reader.i32("I", 3));
  CHECK(I.rows() == 2 && I.cols() == 3 && I(0, 2) == 30 && I(1, 0) == 40);
  const Eigen::MatrixXd I_as_double = gsp::to_eigen<Eigen::MatrixXd>(reader.i32("I", 3));
  CHECK(I_as_double(1, 2) == 60.0);
  const Eigen::MatrixXf A_as_float = gsp::to_eigen<Eigen::MatrixXf>(view);
  CHECK(A_as_float(1, 1) == 5.0f);
  const Eigen::MatrixXi A_as_int = gsp::to_eigen<Eigen::MatrixXi>(view);
  CHECK(A_as_int(0, 2) == 3);
  const auto A_as_i64 = gsp::to_eigen<Eigen::Matrix<int64_t, Eigen::Dynamic, Eigen::Dynamic>>(view);
  CHECK(A_as_i64(1, 0) == 4);

  // Types with a fixed size.
  const auto fixed = gsp::to_eigen<Eigen::Matrix<double, 2, 3>>(view);
  CHECK(fixed(1, 2) == 6.0);
  const auto fixed_cols = gsp::to_eigen<Eigen::Matrix<double, Eigen::Dynamic, 3>>(view);
  CHECK(fixed_cols.rows() == 2 && fixed_cols(1, 1) == 5.0);
  const Eigen::VectorXd column = gsp::to_eigen<Eigen::VectorXd>(reader.f64("column", 1));
  CHECK(column.size() == 3 && column(2) == 9.0);
  const Eigen::Vector3d column3 = gsp::to_eigen<Eigen::Vector3d>(reader.f64("column", 1));
  CHECK(column3(0) == 7.0);
  const Eigen::RowVectorXd row = gsp::to_eigen<Eigen::RowVectorXd>(reader.f64("row", 3));
  CHECK(row.size() == 3 && row(1) == 8.0);
  const Eigen::MatrixXd empty = gsp::to_eigen<Eigen::MatrixXd>(reader.f64("empty", 3));
  CHECK(empty.rows() == 0 && empty.cols() == 3);

  // A fixed size that is not equal to the shape of the array is an error.
  CHECK_THROWS(gsp::to_eigen<Eigen::Matrix3d>(view), gsp::BadInput,
               "an array has the shape 2 x 3, but the function needs the shape 3 x 3");
  CHECK_THROWS(gsp::to_eigen<Eigen::Matrix4d>(view), gsp::BadInput, "needs the shape 4 x 4");
  CHECK_THROWS(gsp::to_eigen<Eigen::VectorXd>(view), gsp::BadInput, "needs the shape n x 1");
  CHECK_THROWS(gsp::to_eigen<Eigen::VectorXd>(reader.f64("row", 3)), gsp::BadInput,
               "an array has the shape 1 x 3, but the function needs the shape n x 1");
  CHECK_THROWS(gsp::to_eigen<Eigen::RowVector2d>(reader.f64("row", 3)), gsp::BadInput,
               "needs the shape 1 x 2");
  CHECK_THROWS(gsp::to_eigen<Eigen::Vector3d>(reader.f64("empty", 3)), gsp::BadInput,
               "an array has the shape 0 x 3");
}

TEST_CASE("eigen.add_writes_row_major_arrays") {
  Eigen::MatrixXd A(2, 3);  // column-major storage
  A << 1, 2, 3, 4, 5, 6;
  gsp::RowMatrix<double> R = A;
  Eigen::MatrixXi I(2, 2);
  I << 1, 2, 3, 4;
  Eigen::Matrix<int64_t, Eigen::Dynamic, 1> L(3);
  L << (int64_t{1} << 40), -2, 3;
  const Eigen::Vector3f f(0.5f, 1.5f, 2.5f);
  const Eigen::RowVector2d row(7.0, 8.0);
  const Eigen::Matrix<double, 2, 2, Eigen::RowMajor> fixed = A.leftCols<2>();
  const Eigen::ArrayXXd array = A.array() + 0.5;

  gsp::Writer writer;
  gsp::add(writer, "A", A);
  gsp::add(writer, "R", R);
  gsp::add(writer, "transpose", A.transpose());
  gsp::add(writer, "expression", 2.0 * A - Eigen::MatrixXd::Ones(2, 3));
  gsp::add(writer, "block", A.block(0, 1, 2, 2));
  gsp::add(writer, "product", A.transpose() * A);
  gsp::add(writer, "I", I);
  gsp::add(writer, "I.cast", I.cast<double>());
  gsp::add(writer, "L", L);
  gsp::add(writer, "f", f);
  gsp::add(writer, "row", row);
  gsp::add(writer, "fixed", fixed);
  gsp::add(writer, "array", array);
  gsp::add(writer, "array.expression", A.array().square());
  gsp::add(writer, "empty", Eigen::MatrixXd(0, 3));
  gsp::add(writer, "map", Eigen::Map<const Eigen::MatrixXd>(A.data(), 3, 2));
  const Bytes bundle = writer.to_bytes();
  const gsp::Reader reader(bundle.data(), bundle.size());

  using Doubles = std::vector<double>;
  CHECK(to_vector(reader.f64("A", 3)) == (Doubles{1, 2, 3, 4, 5, 6}));
  CHECK(to_vector(reader.f64("R", 3)) == (Doubles{1, 2, 3, 4, 5, 6}));
  CHECK(to_vector(reader.f64("transpose", 2)) == (Doubles{1, 4, 2, 5, 3, 6}));
  CHECK(to_vector(reader.f64("expression", 3)) == (Doubles{1, 3, 5, 7, 9, 11}));
  CHECK(to_vector(reader.f64("block", 2)) == (Doubles{2, 3, 5, 6}));
  CHECK(to_vector(reader.f64("product", 3)) == (Doubles{17, 22, 27, 22, 29, 36, 27, 36, 45}));
  CHECK(to_vector(reader.i32("I", 2)) == (std::vector<int32_t>{1, 2, 3, 4}));
  CHECK(to_vector(reader.f64("I.cast", 2)) == (Doubles{1, 2, 3, 4}));
  CHECK(to_vector(reader.i64("L", 1)) == (std::vector<int64_t>{int64_t{1} << 40, -2, 3}));
  CHECK(to_vector(reader.f32("f", 1)) == (std::vector<float>{0.5f, 1.5f, 2.5f}));
  CHECK(to_vector(reader.f64("row", 2)) == (Doubles{7, 8}));
  CHECK_EQ(reader.f64("row").rows, 1);
  CHECK(to_vector(reader.f64("fixed", 2)) == (Doubles{1, 2, 4, 5}));
  CHECK(to_vector(reader.f64("array", 3)) == (Doubles{1.5, 2.5, 3.5, 4.5, 5.5, 6.5}));
  CHECK(to_vector(reader.f64("array.expression", 3)) == (Doubles{1, 4, 9, 16, 25, 36}));
  CHECK_EQ(reader.f64("empty", 3).rows, 0);
  // The map reads the column-major storage of A (1, 4, 2, 5, 3, 6) as a 3 x 2 matrix.
  CHECK(to_vector(reader.f64("map", 2)) == (Doubles{1, 5, 4, 3, 2, 6}));

  // A second array with the same name is an error, as it is for the writer.
  CHECK_THROWS(gsp::add(writer, "A", A), gsp::Error, "two times");
}

TEST_CASE("eigen.add_mesh_writes_dense_vertex_and_face_arrays") {
  Eigen::MatrixXd vertices(3, 3);
  vertices << 0, 0, 0, 1, 0, 0, 0, 1, 0;
  gsp::RowMatrix<int32_t> faces(1, 3);
  faces << 0, 1, 2;
  gsp::Writer writer;
  gsp::add_mesh(writer, vertices, faces, "input");
  const Bytes input = writer.to_bytes();
  const gsp::Reader reader(input.data(), input.size());
  const gsp::MeshView mesh = gsp::read_mesh(reader, "input");
  CHECK_EQ(mesh.V.rows, 3);
  CHECK_EQ(mesh.F(0, 2), 2);

  const support::Result result = support::call("test.mesh_eigen_roundtrip", input);
  CHECK_EQ(result.status, 0);
  const gsp::Reader output(result.bytes.data(), result.bytes.size());
  CHECK_EQ(gsp::read_mesh(output, "output").F(0, 1), 1);
}

TEST_CASE("eigen.round_trip_through_a_function") {
  Eigen::MatrixXd A(2, 3);
  A << 1, 2, 3, 4, 5, 6;
  gsp::Writer writer;
  gsp::add(writer, "A", A);
  const support::Result result = support::call("test.transpose", writer.to_bytes());
  CHECK_EQ(result.status, 0);
  const gsp::Reader reader(result.bytes.data(), result.bytes.size());
  const Eigen::MatrixXd B = gsp::to_eigen<Eigen::MatrixXd>(reader.f64("B", 2));
  CHECK(B.rows() == 3 && B.cols() == 2);
  CHECK(B == A.transpose());
}

int main(int argc, char** argv) {
  return check::run(argc, argv);
}
