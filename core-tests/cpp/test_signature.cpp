#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

using support::Bytes;

GSP_FUNCTION("test.sig_undeclared", in, out,
             gsp::input_points("V"),
             gsp::input("F", gsp::i32).cols(3, 4),
             gsp::input_string("label")) {}

GSP_FUNCTION("test.sig_missing", in, out,
             gsp::input_points("V"),
             gsp::input("F", gsp::i32).cols(3, 4)) {}

GSP_FUNCTION("test.sig_dtype", in, out, gsp::input_points("V")) {}
GSP_FUNCTION("test.sig_cols", in, out, gsp::input("F", gsp::i32).cols(3, 4)) {}
GSP_FUNCTION("test.sig_rows", in, out, gsp::input("M", gsp::f64).shape(4, 4)) {}
GSP_FUNCTION("test.geometry", in, out,
             gsp::input_vectors("N"),
             gsp::input_transform("M"),
             gsp::output_vectors("V"),
             gsp::output_transform("T")) {
  const auto vectors = in.f64("N", 3);
  const auto transform = in.f64("M", 4);
  out.add_f64("V", vectors.data, vectors.rows, vectors.cols);
  out.add_f64("T", transform.data, transform.rows, transform.cols);
}
GSP_FUNCTION("test.geometry_bad_vector_output", in, out, gsp::output_vectors("N")) {
  const double values[2] = {1.0, 2.0};
  out.add_f64("N", values, 1, 2);
}
GSP_FUNCTION("test.geometry_bad_transform_output", in, out, gsp::output_transform("M")) {
  const double values[12] = {};
  out.add_f64("M", values, 3, 4);
}
GSP_FUNCTION("test.sig_rows_of", in, out,
             gsp::input_points("V"),
             gsp::input("S", gsp::f32).cols(1).rows_of("V")) {}
GSP_FUNCTION("test.sig_index", in, out,
             gsp::input_points("V"),
             gsp::input("I", gsp::i64).cols(1).index_of("V")) {}
GSP_FUNCTION("test.sig_index_none_i32", in, out,
             gsp::input_points("V"),
             gsp::input("I", gsp::i32).cols(1).index_of("V").or_none(-2)) {}
GSP_FUNCTION("test.sig_index_none_min_i32", in, out,
             gsp::input_points("V"),
             gsp::input("I", gsp::i32).cols(1).index_of("V").or_none(
                 std::numeric_limits<int32_t>::min())) {}
GSP_FUNCTION("test.sig_index_none_min_i64", in, out,
             gsp::input_points("V"),
             gsp::input("I", gsp::i64).cols(1).index_of("V").or_none(
                 std::numeric_limits<int64_t>::min())) {}
GSP_FUNCTION("test.sig_ragged_index_none", in, out,
             gsp::input_points("V"),
             gsp::input_ragged("groups").rows_of("V").index_of("V").or_none(-1)) {}
GSP_FUNCTION("test.sig_range_count", in, out,
             gsp::input_scalar("count", gsp::i32).range(0, 10)) {}
GSP_FUNCTION("test.sig_any_value_i32", in, out,
             gsp::input_scalar("value", gsp::i32).any_value().optional()) {}
GSP_FUNCTION("test.sig_any_value_i64", in, out,
             gsp::input_scalar("value", gsp::i64).any_value()) {}
GSP_FUNCTION("test.sig_range_positive", in, out,
             gsp::input_scalar("radius", gsp::f64).greater_than(0.0)) {}
GSP_FUNCTION("test.sig_range_any_value", in, out,
             gsp::input_scalar("value", gsp::f64).any_value().greater_than(0.0)) {}
GSP_FUNCTION("test.sig_range_i64", in, out,
             gsp::input_scalar("wide", gsp::i64).range(
                 std::numeric_limits<int64_t>::max() - 1,
                 std::numeric_limits<int64_t>::max())) {}
GSP_FUNCTION("test.sig_ragged_relations", in, out,
             gsp::input_points("V"),
             gsp::input_ragged("groups").rows_of("V").index_of("V")) {}
GSP_FUNCTION("test.sig_finite", in, out, gsp::input_points("V")) {}
GSP_FUNCTION("test.sig_ragged", in, out, gsp::input_ragged("groups")) {}
GSP_FUNCTION("test.sig_mesh", in, out, gsp::input_mesh()) {}
GSP_FUNCTION("test.sig_mesh_quads", in, out, gsp::input_mesh().quads()) {}
GSP_FUNCTION("test.mesh_roundtrip", in, out, gsp::input_mesh(), gsp::output_mesh()) {
  const gsp::MeshView mesh = gsp::read_mesh(in);
  gsp::add_mesh(out, mesh);
}
GSP_FUNCTION("test.raw_mesh_reader", in, out,
             gsp::input_points("V"),
             gsp::input("F", gsp::i32).cols(3),
             gsp::output_mesh()) {
  const gsp::MeshView mesh = gsp::read_mesh(in);
  gsp::add_mesh(out, mesh);
}
GSP_FUNCTION("test.raw_ragged_reader", in, out,
             gsp::input("groups.values", gsp::i32).cols(1),
             gsp::input("groups.offsets", gsp::i32).cols(1),
             gsp::output_ragged("copy")) {
  out.add_ragged_i32("copy", in.ragged_i32("groups"));
}

GSP_FUNCTION("test.sig_entry_order", in, out,
             gsp::input("A", gsp::f64),
             gsp::input("B", gsp::f64)) {}
GSP_FUNCTION("test.sig_parameter_order", in, out,
             gsp::input("A", gsp::f64),
             gsp::input("B", gsp::f64)) {}

GSP_FUNCTION("test.sig_optional", in, out,
             gsp::input("maybe", gsp::i32).cols(1).optional(),
             gsp::input_ragged("groups").optional()) {}

GSP_FUNCTION("test.sig_read_wrong_type", in, out,
             gsp::input("A", gsp::f64),
             gsp::output_scalar("answer", gsp::i32)) {
  (void)in.i32("A");
  out.add_scalar("answer", int32_t{1});
}

GSP_FUNCTION("test.sig_has_undeclared", in, out,
             gsp::input_points("V"),
             gsp::input("F", gsp::i32).cols(3, 4),
             gsp::input_string("label")) {
  (void)in.has("Label");
}
GSP_FUNCTION("test.sig_has_ragged_logical_name", in, out, gsp::input_ragged("groups")) {
  (void)in.has("groups");
}

GSP_FUNCTION("test.out_undeclared", in, out, gsp::output_scalar("answer", gsp::i32)) {
  out.add_scalar("extra", int32_t{1});
}
GSP_FUNCTION("test.out_missing", in, out, gsp::output_scalar("answer", gsp::i32)) {}
GSP_FUNCTION("test.out_dtype", in, out, gsp::output_scalar("answer", gsp::f64)) {
  out.add_scalar("answer", int32_t{1});
}
GSP_FUNCTION("test.out_cols", in, out, gsp::output("M", gsp::f64).cols(3)) {
  const double values[4] = {1, 2, 3, 4};
  out.add_f64("M", values, 2, 2);
}
GSP_FUNCTION("test.out_rows", in, out, gsp::output("M", gsp::f64).shape(4, 3)) {
  const double values[9] = {};
  out.add_f64("M", values, 3, 3);
}
GSP_FUNCTION("test.out_rows_of", in, out,
             gsp::input_points("V"),
             gsp::output("S", gsp::f64).cols(1).rows_of("V")) {
  const double values[5] = {};
  out.add_f64("S", values, 5, 1);
}
GSP_FUNCTION("test.out_index", in, out,
             gsp::input_points("V"),
             gsp::output("I", gsp::i32).cols(1).index_of("V")) {
  const int32_t values[2] = {0, 99};
  out.add_i32("I", values, 2, 1);
}
GSP_FUNCTION("test.out_index_none_i32", in, out,
             gsp::input_mesh("M").triangles(),
             gsp::output("TT", gsp::i32).cols(3).rows_of("M.F").index_of("M.F").or_none(-1)) {
  const int32_t values[6] = {-1, 0, 1, 1, 0, -1};
  out.add_i32("TT", values, 2, 3);
}
GSP_FUNCTION("test.out_index_none_i32_bad", in, out,
             gsp::input_mesh("M").triangles(),
             gsp::output("TT", gsp::i32).cols(3).rows_of("M.F").index_of("M.F").or_none(-1)) {
  const int32_t values[6] = {-1, 0, 2, 1, 0, -1};
  out.add_i32("TT", values, 2, 3);
}
GSP_FUNCTION("test.out_index_none_i64", in, out,
             gsp::input_points("V"),
             gsp::output("I", gsp::i64).cols(1).index_of("V").or_none(
                 std::numeric_limits<int64_t>::min())) {
  const int64_t value = std::numeric_limits<int64_t>::min();
  out.add_i64("I", &value, 1, 1);
}
GSP_FUNCTION("test.out_index_none_i64_bad", in, out,
             gsp::input_points("V"),
             gsp::output("I", gsp::i64).cols(1).index_of("V").or_none(
                 std::numeric_limits<int64_t>::min())) {
  const int64_t values[2] = {std::numeric_limits<int64_t>::min(), -1};
  out.add_i64("I", values, 2, 1);
}
GSP_FUNCTION("test.out_ragged_index_none", in, out,
             gsp::input_points("V"),
             gsp::output_ragged("groups").rows_of("V").index_of("V").or_none(-1)) {
  const int32_t values[3] = {0, -1, 2};
  const int32_t offsets[4] = {0, 1, 2, 3};
  out.add_i32("groups.values", values, 3, 1);
  out.add_i32("groups.offsets", offsets, 4, 1);
}
GSP_FUNCTION("test.out_ragged_index_none_bad", in, out,
             gsp::input_points("V"),
             gsp::output_ragged("groups").rows_of("V").index_of("V").or_none(-1)) {
  const int32_t values[3] = {0, -1, -2};
  const int32_t offsets[4] = {0, 1, 2, 3};
  out.add_i32("groups.values", values, 3, 1);
  out.add_i32("groups.offsets", offsets, 4, 1);
}
GSP_FUNCTION("test.out_range", in, out,
             gsp::output_scalar("answer", gsp::i32).range(0, 10)) {
  out.add_scalar("answer", int32_t{11});
}
GSP_FUNCTION("test.out_range_any_value", in, out,
             gsp::output_scalar("value", gsp::f64).any_value().greater_than(0.0)) {
  out.add_scalar("value", std::numeric_limits<double>::quiet_NaN());
}
GSP_FUNCTION("test.out_ragged_rows", in, out,
             gsp::input_points("V"),
             gsp::output_ragged("groups").rows_of("V")) {
  const int32_t values[2] = {0, 1};
  const int32_t offsets[3] = {0, 1, 2};
  out.add_i32("groups.values", values, 2, 1);
  out.add_i32("groups.offsets", offsets, 3, 1);
}
GSP_FUNCTION("test.out_ragged_indices", in, out,
             gsp::input_points("V"),
             gsp::output_ragged("groups").index_of("V")) {
  const int32_t values[3] = {0, 1, 3};
  const int32_t offsets[4] = {0, 1, 2, 3};
  out.add_i32("groups.values", values, 3, 1);
  out.add_i32("groups.offsets", offsets, 4, 1);
}
GSP_FUNCTION("test.out_finite", in, out, gsp::output_points("P")) {
  const double values[3] = {1, std::numeric_limits<double>::infinity(), 3};
  out.add_f64("P", values, 1, 3);
}
GSP_FUNCTION("test.out_ragged", in, out, gsp::output_ragged("groups")) {
  out.add_i32("groups.values", nullptr, 0, 1);
}
GSP_FUNCTION("test.out_ragged_start", in, out, gsp::output_ragged("groups")) {
  const int32_t values[2] = {1, 2};
  const int32_t offsets[2] = {1, 2};
  out.add_i32("groups.values", values, 2, 1);
  out.add_i32("groups.offsets", offsets, 2, 1);
}
GSP_FUNCTION("test.out_ragged_decrease", in, out, gsp::output_ragged("groups")) {
  const int32_t values[2] = {1, 2};
  const int32_t offsets[3] = {0, 2, 1};
  out.add_i32("groups.values", values, 2, 1);
  out.add_i32("groups.offsets", offsets, 3, 1);
}
GSP_FUNCTION("test.out_ragged_end", in, out, gsp::output_ragged("groups")) {
  const int32_t values[2] = {1, 2};
  const int32_t offsets[2] = {0, 1};
  out.add_i32("groups.values", values, 2, 1);
  out.add_i32("groups.offsets", offsets, 2, 1);
}
GSP_FUNCTION("test.out_mesh_index", in, out, gsp::output_mesh()) {
  const double vertices[6] = {0, 0, 0, 1, 0, 0};
  const int32_t faces[3] = {0, 1, 2};
  out.add_f64("V", vertices, 2, 3);
  out.add_i32("F", faces, 1, 3);
}
GSP_FUNCTION("test.out_mesh_cols", in, out, gsp::output_mesh()) {
  const double vertices[3] = {0, 0, 0};
  const int32_t faces[5] = {0, 0, 0, 0, 0};
  out.add_f64("V", vertices, 1, 3);
  out.add_i32("F", faces, 1, 5);
}
GSP_FUNCTION("test.out_mesh_quads", in, out, gsp::output_mesh().quads()) {
  const double vertices[9] = {};
  const int32_t faces[4] = {0, 1, 2, 2};
  out.add_f64("V", vertices, 3, 3);
  out.add_i32("F", faces, 1, 4);
}
GSP_FUNCTION("test.out_mesh_quads_bad", in, out, gsp::output_mesh().quads()) {
  const double vertices[9] = {};
  const int32_t faces[3] = {0, 1, 2};
  out.add_f64("V", vertices, 3, 3);
  out.add_i32("F", faces, 1, 3);
}
GSP_FUNCTION("test.out_optional", in, out, gsp::output_ragged("groups").optional()) {}
GSP_FUNCTION("test.out_optional_half", in, out,
             gsp::output_ragged("groups").optional()) {
  out.add_i32("groups.values", nullptr, 0, 1);
}
GSP_FUNCTION("test.out_entry_order", in, out,
             gsp::output_scalar("A", gsp::i32),
             gsp::output_scalar("B", gsp::i32)) {
  out.add_scalar("extra_first", int32_t{1});
  out.add_scalar("extra_second", int32_t{2});
}
GSP_FUNCTION("test.out_parameter_order", in, out,
             gsp::output_scalar("A", gsp::f64),
             gsp::output_scalar("B", gsp::i32)) {
  out.add_scalar("A", int32_t{1});
}
GSP_FUNCTION("test.out_rows_of_output", in, out,
             gsp::output("S", gsp::f64).rows_of("V"),
             gsp::output_points("V")) {
  const double values[3] = {1, 2, 3};
  const double vertices[9] = {};
  out.add_f64("S", values, 3, 1);
  out.add_f64("V", vertices, 3, 3);
}

namespace {

void check_result(const support::Result& result, int32_t status, std::string_view message) {
  CHECK_EQ(result.status, status);
  CHECK_EQ(result.text(), message);
}

Bytes mesh_input(size_t vertex_rows, const int32_t* faces, size_t face_rows, size_t face_cols) {
  gsp::Writer writer;
  std::vector<double> vertices(vertex_rows * 3, 0.0);
  writer.add_f64("V", vertices.data(), vertex_rows, 3);
  writer.add_i32("F", faces, face_rows, face_cols);
  return writer.to_bytes();
}

Bytes ragged_input(const int32_t* values,
                   size_t value_count,
                   const int32_t* offsets,
                   size_t offset_count,
                   std::string_view name = "groups") {
  gsp::Writer writer;
  writer.add_i32(std::string(name) + ".values", values, value_count, 1);
  writer.add_i32(std::string(name) + ".offsets", offsets, offset_count, 1);
  return writer.to_bytes();
}

}

TEST_CASE("signature.input_undeclared_precedes_missing_and_uses_entry_order") {
  gsp::Writer writer;
  writer.add_scalar("Label", int32_t{1});
  writer.add_scalar("Extra", int32_t{2});
  const double a = 1.0;
  writer.add_scalar("A", a);
  check_result(support::call("test.sig_entry_order", writer.to_bytes()), 3,
               "test.sig_entry_order: input \"Label\" is not an input of this function "
               "(its inputs are \"A\", \"B\")");
}

TEST_CASE("signature.required_input_missing_lists_actual_arrays") {
  gsp::Writer writer;
  const int32_t faces[3] = {0, 0, 0};
  writer.add_i32("F", faces, 1, 3);
  check_result(support::call("test.sig_missing", writer.to_bytes()), 3,
               "test.sig_missing: input \"V\" is missing (the input has \"F\")");
}

TEST_CASE("signature.dtype_columns_rows_and_parameter_order") {
  gsp::Writer wrong_dtype;
  wrong_dtype.add_scalar("V", int32_t{1});
  check_result(support::call("test.sig_dtype", wrong_dtype.to_bytes()), 3,
               "test.sig_dtype: input \"V\" must have the type f64, but it has the type i32");

  gsp::Writer wrong_columns;
  const int32_t faces[30] = {};
  wrong_columns.add_i32("F", faces, 6, 5);
  check_result(support::call("test.sig_cols", wrong_columns.to_bytes()), 3,
               "test.sig_cols: input \"F\" must have 3 or 4 columns, but its shape is 6 x 5");

  gsp::Writer wrong_rows;
  const double matrix[12] = {};
  wrong_rows.add_f64("M", matrix, 3, 4);
  check_result(support::call("test.sig_rows", wrong_rows.to_bytes()), 3,
               "test.sig_rows: input \"M\" must have 4 rows, but its shape is 3 x 4");

  gsp::Writer order;
  order.add_scalar("A", int32_t{1});
  check_result(support::call("test.sig_parameter_order", order.to_bytes()), 3,
               "test.sig_parameter_order: input \"A\" must have the type f64, but it has the type i32");
}

TEST_CASE("signature.vector_and_transform_geometry_use_array_validation") {
  const double vector[3] = {1.0, 2.0, 3.0};
  const double matrix[16] = {
      1.0, 0.0, 0.0, 1.0,
      0.0, 1.0, 0.0, 2.0,
      0.0, 0.0, 1.0, 3.0,
      0.0, 0.0, 0.0, 1.0,
  };
  gsp::Writer valid;
  valid.add_f64("N", vector, 1, 3);
  valid.add_f64("M", matrix, 4, 4);
  const support::Result roundtrip = support::call("test.geometry", valid.to_bytes());
  CHECK_EQ(roundtrip.status, 0);
  if (roundtrip.status == 0) {
    const gsp::Reader output(roundtrip.bytes.data(), roundtrip.bytes.size());
    CHECK_EQ(output.f64("V", 3)(0, 2), 3.0);
    CHECK_EQ(output.f64("T", 4)(2, 3), 3.0);
  }

  gsp::Writer wrong_vector;
  wrong_vector.add_f64("N", vector, 1, 2);
  wrong_vector.add_f64("M", matrix, 4, 4);
  CHECK(support::call("test.geometry", wrong_vector.to_bytes()).text().find(
            "input \"N\" must have 3 columns") != std::string::npos);

  gsp::Writer wrong_transform;
  wrong_transform.add_f64("N", vector, 1, 3);
  wrong_transform.add_f64("M", matrix, 4, 3);
  CHECK(support::call("test.geometry", wrong_transform.to_bytes()).text().find(
            "input \"M\" must have 4 columns") != std::string::npos);

  gsp::Writer wrong_transform_rows;
  wrong_transform_rows.add_f64("N", vector, 1, 3);
  wrong_transform_rows.add_f64("M", matrix, 3, 4);
  CHECK(support::call("test.geometry", wrong_transform_rows.to_bytes()).text().find(
            "input \"M\" must have 4 rows") != std::string::npos);

  const double non_finite_vector[3] = {1.0, std::numeric_limits<double>::infinity(), 3.0};
  gsp::Writer non_finite;
  non_finite.add_f64("N", non_finite_vector, 1, 3);
  non_finite.add_f64("M", matrix, 4, 4);
  CHECK(support::call("test.geometry", non_finite.to_bytes()).text().find(
            "accepts only finite values") != std::string::npos);

  gsp::Writer empty_input;
  const Bytes empty_bundle = empty_input.to_bytes();
  const support::Result bad_vector_output =
      support::call("test.geometry_bad_vector_output", empty_bundle);
  CHECK_EQ(bad_vector_output.status, 4);
  CHECK(bad_vector_output.text().find("output \"N\" must have 3 columns") != std::string::npos);

  const support::Result bad_transform_output =
      support::call("test.geometry_bad_transform_output", empty_bundle);
  CHECK_EQ(bad_transform_output.status, 4);
  CHECK(bad_transform_output.text().find("output \"M\" must have 4 rows") != std::string::npos);
}

TEST_CASE("signature.rows_of_index_and_finite_checks") {
  gsp::Writer rows;
  std::vector<double> vertices(8 * 3, 0.0);
  std::vector<float> values(5, 1.0f);
  rows.add_f64("V", vertices.data(), 8, 3);
  rows.add_f32("S", values.data(), 5, 1);
  check_result(support::call("test.sig_rows_of", rows.to_bytes()), 3,
               "test.sig_rows_of: input \"S\" must have one row for each row of \"V\" "
               "(8 rows), but it has 5 rows");

  const int32_t faces[6] = {0, 1, 2, 0, 1, 99};
  check_result(support::call("test.sig_mesh", mesh_input(8, faces, 2, 3)), 3,
               "test.sig_mesh: input \"F\" has the index 99 at row 1, column 2, "
               "but \"V\" has 8 rows");

  gsp::Writer indices;
  indices.add_f64("V", vertices.data(), 8, 3);
  const int64_t ids[2] = {0, 99};
  indices.add_i64("I", ids, 2, 1);
  check_result(support::call("test.sig_index", indices.to_bytes()), 3,
               "test.sig_index: input \"I\" has the index 99 at row 1, column 0, "
               "but \"V\" has 8 rows");

  gsp::Writer non_finite;
  std::vector<double> points(4 * 3, 0.0);
  points[9] = std::numeric_limits<double>::quiet_NaN();
  non_finite.add_f64("V", points.data(), 4, 3);
  check_result(support::call("test.sig_finite", non_finite.to_bytes()), 3,
               "test.sig_finite: input \"V\" has the value nan at row 3, column 0, "
               "but the function accepts only finite values");
}

TEST_CASE("signature.ranges_validate_inputs_and_outputs") {
  gsp::Writer below;
  below.add_scalar("count", int32_t{-1});
  const support::Result below_result = support::call("test.sig_range_count", below.to_bytes());
  CHECK_EQ(below_result.status, 3);
  CHECK(below_result.text().find("has the value -1") != std::string::npos);
  CHECK(below_result.text().find("count must be from 0 to 10") != std::string::npos);

  gsp::Writer above;
  above.add_scalar("count", int32_t{11});
  const support::Result above_result = support::call("test.sig_range_count", above.to_bytes());
  CHECK_EQ(above_result.status, 3);
  CHECK(above_result.text().find("has the value 11") != std::string::npos);
  CHECK(above_result.text().find("count must be from 0 to 10") != std::string::npos);

  gsp::Writer exclusive_minimum;
  exclusive_minimum.add_scalar("radius", 0.0);
  const support::Result positive_result =
      support::call("test.sig_range_positive", exclusive_minimum.to_bytes());
  CHECK_EQ(positive_result.status, 3);
  CHECK(positive_result.text().find("has the value 0") != std::string::npos);
  CHECK(positive_result.text().find("radius must be greater than 0") != std::string::npos);

  gsp::Writer non_finite_range;
  non_finite_range.add_scalar("radius", std::numeric_limits<double>::quiet_NaN());
  const support::Result non_finite_result =
      support::call("test.sig_range_positive", non_finite_range.to_bytes());
  CHECK_EQ(non_finite_result.status, 3);
  CHECK(non_finite_result.text().find("has the value nan") != std::string::npos);
  CHECK(non_finite_result.text().find("radius must be greater than 0") != std::string::npos);

  gsp::Writer any_nan;
  any_nan.add_scalar("value", std::numeric_limits<double>::quiet_NaN());
  CHECK_EQ(support::call("test.sig_range_any_value", any_nan.to_bytes()).status, 0);
  gsp::Writer any_infinity;
  any_infinity.add_scalar("value", std::numeric_limits<double>::infinity());
  CHECK_EQ(support::call("test.sig_range_any_value", any_infinity.to_bytes()).status, 0);
  gsp::Writer any_finite_below;
  any_finite_below.add_scalar("value", -1.0);
  CHECK_EQ(support::call("test.sig_range_any_value", any_finite_below.to_bytes()).status, 3);
  CHECK_EQ(support::call("test.out_range_any_value").status, 0);

  gsp::Writer valid;
  valid.add_scalar("count", int32_t{10});
  CHECK_EQ(support::call("test.sig_range_count", valid.to_bytes()).status, 0);

  const support::Result output = support::call("test.out_range");
  CHECK_EQ(output.status, 4);
  CHECK(output.text().find("has the value 11") != std::string::npos);
  CHECK(output.text().find("answer must be from 0 to 10") != std::string::npos);

  gsp::Writer i64_maximum;
  i64_maximum.add_scalar("wide", std::numeric_limits<int64_t>::max());
  CHECK_EQ(support::call("test.sig_range_i64", i64_maximum.to_bytes()).status, 0);
  gsp::Writer i64_below;
  i64_below.add_scalar("wide", std::numeric_limits<int64_t>::max() - 2);
  const support::Result i64_below_result =
      support::call("test.sig_range_i64", i64_below.to_bytes());
  CHECK_EQ(i64_below_result.status, 3);
  CHECK(i64_below_result.text().find("must be from 9223372036854775806 to "
                                     "9223372036854775807") != std::string::npos);
}

TEST_CASE("signature.integer_scalar_any_value_accepts_dtype_extremes") {
  CHECK_EQ(support::call("test.sig_any_value_i32").status, 0);

  gsp::Writer i32_minimum;
  i32_minimum.add_scalar("value", std::numeric_limits<int32_t>::min());
  CHECK_EQ(support::call("test.sig_any_value_i32", i32_minimum.to_bytes()).status, 0);

  gsp::Writer i32_maximum;
  i32_maximum.add_scalar("value", std::numeric_limits<int32_t>::max());
  CHECK_EQ(support::call("test.sig_any_value_i32", i32_maximum.to_bytes()).status, 0);

  gsp::Writer i64_minimum;
  i64_minimum.add_scalar("value", std::numeric_limits<int64_t>::min());
  CHECK_EQ(support::call("test.sig_any_value_i64", i64_minimum.to_bytes()).status, 0);

  gsp::Writer i64_maximum;
  i64_maximum.add_scalar("value", std::numeric_limits<int64_t>::max());
  CHECK_EQ(support::call("test.sig_any_value_i64", i64_maximum.to_bytes()).status, 0);
}

TEST_CASE("signature.ragged_rows_of_and_index_of_validate_lists") {
  const double vertices[9] = {};
  const int32_t good_values[3] = {0, 1, 2};
  const int32_t good_offsets[4] = {0, 1, 2, 3};
  gsp::Writer valid;
  valid.add_f64("V", vertices, 3, 3);
  valid.add_i32("groups.values", good_values, 3, 1);
  valid.add_i32("groups.offsets", good_offsets, 4, 1);
  CHECK_EQ(support::call("test.sig_ragged_relations", valid.to_bytes()).status, 0);

  const int32_t two_offsets[3] = {0, 1, 3};
  gsp::Writer wrong_rows;
  wrong_rows.add_f64("V", vertices, 3, 3);
  wrong_rows.add_i32("groups.values", good_values, 3, 1);
  wrong_rows.add_i32("groups.offsets", two_offsets, 3, 1);
  const support::Result rows_result =
      support::call("test.sig_ragged_relations", wrong_rows.to_bytes());
  CHECK_EQ(rows_result.status, 3);
  CHECK(rows_result.text().find("must have one list for each row of \"V\"") !=
        std::string::npos);

  const int32_t bad_values[3] = {0, 1, 3};
  gsp::Writer wrong_index;
  wrong_index.add_f64("V", vertices, 3, 3);
  wrong_index.add_i32("groups.values", bad_values, 3, 1);
  wrong_index.add_i32("groups.offsets", good_offsets, 4, 1);
  const support::Result index_result =
      support::call("test.sig_ragged_relations", wrong_index.to_bytes());
  CHECK_EQ(index_result.status, 3);
  CHECK(index_result.text().find("has the index 3") != std::string::npos);

  gsp::Writer output_vertices;
  output_vertices.add_f64("V", vertices, 3, 3);
  const support::Result output_rows =
      support::call("test.out_ragged_rows", output_vertices.to_bytes());
  CHECK_EQ(output_rows.status, 4);
  CHECK(output_rows.text().find("must have one list for each row of \"V\"") !=
        std::string::npos);
  const support::Result output_indices =
      support::call("test.out_ragged_indices", output_vertices.to_bytes());
  CHECK_EQ(output_indices.status, 4);
  CHECK(output_indices.text().find("has the index 3") != std::string::npos);
}

TEST_CASE("signature.ragged_pair_is_present_together") {
  const int32_t values[2] = {1, 2};
  const int32_t start_offsets[2] = {1, 2};
  gsp::Writer partial;
  partial.add_i32("groups.values", values, 2, 1);
  check_result(support::call("test.sig_ragged", partial.to_bytes()), 3,
               "test.sig_ragged: input \"groups.offsets\" is missing, "
               "but \"groups.values\" is present");
  CHECK_EQ(support::call("test.sig_optional").status, 0);

  gsp::Writer optional_partial;
  optional_partial.add_i32("groups.values", values, 2, 1);
  check_result(support::call("test.sig_optional", optional_partial.to_bytes()), 3,
               "test.sig_optional: input \"groups.offsets\" is missing, "
               "but \"groups.values\" is present");

  check_result(support::call("test.sig_ragged", ragged_input(values, 2, start_offsets, 2)), 3,
               "test.sig_ragged: input \"groups.offsets\" must start with 0, but it has the "
               "value 1 at row 0, column 0");

  const int32_t decreasing_offsets[3] = {0, 2, 1};
  check_result(support::call("test.sig_ragged", ragged_input(values, 2, decreasing_offsets, 3)), 3,
               "test.sig_ragged: input \"groups.offsets\" must not decrease, but it has the "
               "value 1 at row 2, column 0, which is less than the previous value 2 at row 1, "
               "column 0");

  const int32_t ending_offsets[2] = {0, 1};
  check_result(support::call("test.sig_ragged", ragged_input(values, 2, ending_offsets, 2)), 3,
               "test.sig_ragged: input \"groups.offsets\" must end with the value count of "
               "\"groups.values\" (2), but it ends with the value 1 at row 1, column 0");
}

TEST_CASE("signature.read_and_has_faults_are_internal") {
  gsp::Writer wrong_read;
  wrong_read.add_scalar("A", 1.0);
  check_result(support::call("test.sig_read_wrong_type", wrong_read.to_bytes()), 4,
               "test.sig_read_wrong_type: the function and its signature disagree: "
               "input \"A\" must have the type i32, but it has the type f64");

  gsp::Writer inputs;
  const double vertices[3] = {0, 0, 0};
  const int32_t face[3] = {0, 0, 0};
  inputs.add_f64("V", vertices, 1, 3);
  inputs.add_i32("F", face, 1, 3);
  inputs.add_str("label", "x");
  check_result(support::call("test.sig_has_undeclared", inputs.to_bytes()), 4,
               "test.sig_has_undeclared: the function and its signature disagree: "
               "input \"Label\" is not an input of this function "
               "(its inputs are \"V\", \"F\", \"label\")");

  const int32_t ragged_values[2] = {1, 2};
  const int32_t ragged_offsets[2] = {0, 2};
  const Bytes valid_ragged = ragged_input(ragged_values, 2, ragged_offsets, 2);
  check_result(support::call("test.sig_has_ragged_logical_name", valid_ragged), 4,
               "test.sig_has_ragged_logical_name: the function and its signature disagree: "
               "input \"groups\" is not an input of this function "
               "(its inputs are \"groups.values\", \"groups.offsets\")");

  const int32_t bad_face[3] = {0, 0, 3};
  check_result(support::call("test.raw_mesh_reader", mesh_input(3, bad_face, 1, 3)), 4,
               "test.raw_mesh_reader: the function and its signature disagree: input \"F\" has "
               "the index 3 at row 0, column 2, but \"V\" has 3 rows");

  gsp::Writer ragged;
  const int32_t values[2] = {1, 2};
  const int32_t offsets[2] = {1, 2};
  ragged.add_i32("groups.values", values, 2, 1);
  ragged.add_i32("groups.offsets", offsets, 2, 1);
  check_result(support::call("test.raw_ragged_reader", ragged.to_bytes()), 4,
               "test.raw_ragged_reader: the function and its signature disagree: input "
               "\"groups.offsets\" must start with 0, but it has the value 1 at row 0, "
               "column 0");
}

TEST_CASE("signature.quad_mesh_requires_four_columns_and_accepts_padded_triangles") {
  const int32_t padded_triangle[4] = {0, 1, 2, 2};
  CHECK_EQ(support::call("test.sig_mesh_quads",
                         mesh_input(3, padded_triangle, 1, 4)).status, 0);

  const int32_t triangle[3] = {0, 1, 2};
  check_result(support::call("test.sig_mesh_quads",
                             mesh_input(3, triangle, 1, 3)), 3,
               "test.sig_mesh_quads: input \"F\" must have 4 columns, but its shape is 1 x 3");
}

TEST_CASE("signature.output_undeclared_missing_dtype_and_shape") {
  check_result(support::call("test.out_undeclared"), 4,
               "test.out_undeclared: the function broke its signature: output \"extra\" is not an "
               "output of this function (its outputs are \"answer\")");
  check_result(support::call("test.out_missing"), 4,
               "test.out_missing: the function broke its signature: output \"answer\" is missing "
               "(the output has no arrays)");
  check_result(support::call("test.out_dtype"), 4,
               "test.out_dtype: the function broke its signature: output \"answer\" must have the "
               "type f64, but it has the type i32");
  check_result(support::call("test.out_cols"), 4,
               "test.out_cols: the function broke its signature: output \"M\" must have 3 columns, "
               "but its shape is 2 x 2");
  check_result(support::call("test.out_rows"), 4,
               "test.out_rows: the function broke its signature: output \"M\" must have 4 rows, "
               "but its shape is 3 x 3");
  check_result(support::call("test.out_entry_order"), 4,
               "test.out_entry_order: the function broke its signature: output \"extra_first\" "
               "is not an output of this function (its outputs are \"A\", \"B\")");
  check_result(support::call("test.out_parameter_order"), 4,
               "test.out_parameter_order: the function broke its signature: output \"A\" must have "
               "the type f64, but it has the type i32");
}

TEST_CASE("signature.output_relations_finite_and_pairs") {
  gsp::Writer input;
  const double vertices[24] = {};
  input.add_f64("V", vertices, 8, 3);
  check_result(support::call("test.out_rows_of", input.to_bytes()), 4,
               "test.out_rows_of: the function broke its signature: output \"S\" must have one row "
               "for each row of \"V\" (8 rows), but it has 5 rows");
  check_result(support::call("test.out_index", input.to_bytes()), 4,
               "test.out_index: the function broke its signature: output \"I\" has the index 99 at "
               "row 1, column 0, but \"V\" has 8 rows");
  check_result(support::call("test.out_finite"), 4,
               "test.out_finite: the function broke its signature: output \"P\" has the value inf "
               "at row 0, column 1, but the function accepts only finite values");
  check_result(support::call("test.out_ragged"), 4,
               "test.out_ragged: the function broke its signature: output \"groups.offsets\" is "
               "missing, but \"groups.values\" is present");
  check_result(support::call("test.out_ragged_start"), 4,
               "test.out_ragged_start: the function broke its signature: output "
               "\"groups.offsets\" must start with 0, but it has the value 1 at row 0, column 0");
  check_result(support::call("test.out_ragged_decrease"), 4,
               "test.out_ragged_decrease: the function broke its signature: output "
               "\"groups.offsets\" must not decrease, but it has the value 1 at row 2, column 0, "
               "which is less than the previous value 2 at row 1, column 0");
  check_result(support::call("test.out_ragged_end"), 4,
               "test.out_ragged_end: the function broke its signature: output "
               "\"groups.offsets\" must end with the value count of \"groups.values\" (2), "
               "but it ends with the value 1 at row 1, column 0");
  check_result(support::call("test.out_optional_half"), 4,
               "test.out_optional_half: the function broke its signature: output "
               "\"groups.offsets\" is missing, but \"groups.values\" is present");
  check_result(support::call("test.out_mesh_index"), 4,
               "test.out_mesh_index: the function broke its signature: output \"F\" has the index 2 "
               "at row 0, column 2, but \"V\" has 2 rows");
  check_result(support::call("test.out_mesh_cols"), 4,
               "test.out_mesh_cols: the function broke its signature: output \"F\" must have 3 or 4 "
               "columns, but its shape is 1 x 5");
  CHECK_EQ(support::call("test.out_mesh_quads").status, 0);
  check_result(support::call("test.out_mesh_quads_bad"), 4,
               "test.out_mesh_quads_bad: the function broke its signature: output \"F\" must have 4 "
               "columns, but its shape is 1 x 3");
  CHECK_EQ(support::call("test.out_optional").status, 0);
  const support::Result output_reference = support::call("test.out_rows_of_output");
  CHECK_EQ(output_reference.status, 0);
  const gsp::Reader output_reference_reader(output_reference.bytes.data(), output_reference.bytes.size());
  CHECK_EQ(output_reference_reader.f64("S", 1).rows, 3);
}

TEST_CASE("signature.output_mesh_helpers_and_optional_access") {
  const int32_t face[3] = {0, 1, 2};
  const Bytes input = mesh_input(3, face, 1, 3);
  const gsp::Reader reader(input.data(), input.size());
  const gsp::MeshView mesh = gsp::read_mesh(reader);
  CHECK_EQ(mesh.V.rows, 3);
  CHECK_EQ(mesh.F(0, 2), 2);
  CHECK_EQ(mesh.vertex_count(), 3);
  CHECK_EQ(mesh.face_count(), 1);
  CHECK_EQ(mesh.face_size(), 3);

  gsp::Writer writer;
  gsp::add_mesh(writer, mesh, "copy");
  const Bytes copied = writer.to_bytes();
  const gsp::Reader copied_reader(copied.data(), copied.size());
  CHECK_EQ(copied_reader.f64("copy.V", 3).rows, 3);
  CHECK_EQ(copied_reader.i32("copy.F", 3)(0, 2), 2);

  double raw_vertices[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
  int32_t raw_faces[3] = {0, 1, 2};
  gsp::Writer raw_writer;
  gsp::add_mesh(raw_writer, raw_vertices, 3, raw_faces, 1, 3, "raw");
  raw_vertices[0] = 99;
  raw_faces[0] = 99;
  const Bytes raw_copy = raw_writer.to_bytes();
  const gsp::Reader raw_reader(raw_copy.data(), raw_copy.size());
  const gsp::MeshView raw_mesh = gsp::read_mesh(raw_reader, "raw");
  CHECK_EQ(raw_mesh.vertex_count(), 3);
  CHECK_EQ(raw_mesh.face_count(), 1);
  CHECK_EQ(raw_mesh.face_size(), 3);
  CHECK_EQ(raw_mesh.V(0, 0), 0.0);
  CHECK_EQ(raw_mesh.F(0, 0), 0);

  gsp::Writer invalid_mesh_writer;
  bool rejected_face_size = false;
  try {
    gsp::add_mesh(invalid_mesh_writer, raw_vertices, 3, raw_faces, 1, 2);
  } catch (const gsp::WriterError& error) {
    rejected_face_size = std::string_view(error.what()) ==
                         "mesh face size must be 3 or 4, but it is 2";
  }
  CHECK(rejected_face_size);
  CHECK(invalid_mesh_writer.descriptors().empty());

  const support::Result echoed = support::call("gsp.echo", input);
  CHECK_EQ(echoed.status, 0);
  const gsp::Reader echoed_reader(echoed.bytes.data(), echoed.bytes.size());
  const gsp::MeshView echoed_mesh = gsp::read_mesh(echoed_reader);
  CHECK_EQ(echoed_mesh.F(0, 1), 1);

  const support::Result roundtrip = support::call("test.mesh_roundtrip", input);
  CHECK_EQ(roundtrip.status, 0);
  const gsp::Reader roundtrip_reader(roundtrip.bytes.data(), roundtrip.bytes.size());
  CHECK_EQ(gsp::read_mesh(roundtrip_reader).F(0, 2), 2);
}

TEST_CASE("signature.read_mesh_validates_without_a_signature") {
  const double vertices[9] = {};
  const int32_t wrong_vertices[9] = {};
  const int32_t faces[3] = {0, 1, 2};

  gsp::Writer wrong_vertex_type;
  wrong_vertex_type.add_i32("V", wrong_vertices, 3, 3);
  wrong_vertex_type.add_i32("F", faces, 1, 3);
  const Bytes wrong_vertex_type_bytes = wrong_vertex_type.to_bytes();
  const gsp::Reader wrong_vertex_type_reader(wrong_vertex_type_bytes.data(),
                                             wrong_vertex_type_bytes.size());
  CHECK_THROWS(gsp::read_mesh(wrong_vertex_type_reader), gsp::BadInput,
               "input \"V\" must have the type f64");

  gsp::Writer wrong_vertex_columns;
  wrong_vertex_columns.add_f64("V", vertices, 3, 2);
  wrong_vertex_columns.add_i32("F", faces, 1, 3);
  const Bytes wrong_vertex_columns_bytes = wrong_vertex_columns.to_bytes();
  const gsp::Reader wrong_vertex_columns_reader(wrong_vertex_columns_bytes.data(),
                                                wrong_vertex_columns_bytes.size());
  CHECK_THROWS(gsp::read_mesh(wrong_vertex_columns_reader), gsp::BadInput,
               "input \"V\" must have 3 columns");

  gsp::Writer wrong_face_columns;
  wrong_face_columns.add_f64("V", vertices, 3, 3);
  wrong_face_columns.add_i32("F", faces, 1, 2);
  const Bytes wrong_face_columns_bytes = wrong_face_columns.to_bytes();
  const gsp::Reader wrong_face_columns_reader(wrong_face_columns_bytes.data(),
                                              wrong_face_columns_bytes.size());
  CHECK_THROWS(gsp::read_mesh(wrong_face_columns_reader), gsp::BadInput,
               "input \"F\" must have 3 or 4 columns");

  const double two_vertices[6] = {};
  gsp::Writer bad_index;
  bad_index.add_f64("V", two_vertices, 2, 3);
  bad_index.add_i32("F", faces, 1, 3);
  const Bytes bad_index_bytes = bad_index.to_bytes();
  const gsp::Reader bad_index_reader(bad_index_bytes.data(), bad_index_bytes.size());
  CHECK_THROWS(gsp::read_mesh(bad_index_reader), gsp::BadInput,
               "input \"F\" has the index 2 at row 0, column 2");
}

TEST_CASE("signature.param_modifiers_return_changed_values") {
  const gsp::Param base = gsp::input("A", gsp::f64);
  const gsp::Param one = base.cols(1);
  const gsp::Param two = base.cols(1, 2);
  const gsp::Param three = base.cols(1, 2, 3);
  const gsp::Param four = base.cols(1, 2, 3, 4);
  CHECK(base.column_counts.empty());
  CHECK(one.column_counts == std::vector<uint32_t>{1});
  CHECK(two.column_counts == (std::vector<uint32_t>{1, 2}));
  CHECK(three.column_counts == (std::vector<uint32_t>{1, 2, 3}));
  CHECK(four.column_counts == (std::vector<uint32_t>{1, 2, 3, 4}));
  CHECK(gsp::input("M", gsp::f64).rows(7).row_count == 7);
  const gsp::Param shaped = gsp::input("M", gsp::f64).shape(4, 3);
  CHECK(shaped.row_count == 4 && shaped.column_counts == std::vector<uint32_t>{3});
  CHECK(!base.is_optional && base.finite);
  CHECK(base.optional().is_optional);
  CHECK(!base.any_value().finite);
}

TEST_CASE("signature.index_none_validates_array_indices") {
  const double vertices[6] = {};
  const int32_t valid_i32[3] = {0, -2, 1};
  gsp::Writer valid;
  valid.add_f64("V", vertices, 2, 3);
  valid.add_i32("I", valid_i32, 3, 1);
  CHECK_EQ(support::call("test.sig_index_none_i32", valid.to_bytes()).status, 0);

  const int32_t wrong_none[3] = {0, -1, 1};
  gsp::Writer invalid_none;
  invalid_none.add_f64("V", vertices, 2, 3);
  invalid_none.add_i32("I", wrong_none, 3, 1);
  const support::Result invalid_none_result =
      support::call("test.sig_index_none_i32", invalid_none.to_bytes());
  CHECK_EQ(invalid_none_result.status, 3);
  CHECK(invalid_none_result.text().find("has the index -1") != std::string::npos);

  const int32_t int32_none = std::numeric_limits<int32_t>::min();
  gsp::Writer zero_rows;
  zero_rows.add_f64("V", nullptr, 0, 3);
  zero_rows.add_i32("I", &int32_none, 1, 1);
  CHECK_EQ(support::call("test.sig_index_none_min_i32", zero_rows.to_bytes()).status, 0);

  const double one_vertex[3] = {};
  const int32_t sentinel_before_invalid[2] = {int32_none, 1};
  gsp::Writer bad_after_none;
  bad_after_none.add_f64("V", one_vertex, 1, 3);
  bad_after_none.add_i32("I", sentinel_before_invalid, 2, 1);
  const support::Result bad_after_none_result =
      support::call("test.sig_index_none_min_i32", bad_after_none.to_bytes());
  CHECK_EQ(bad_after_none_result.status, 3);
  CHECK(bad_after_none_result.text().find("has the index 1") != std::string::npos);

  const int64_t int64_none = std::numeric_limits<int64_t>::min();
  gsp::Writer i64_zero_rows;
  i64_zero_rows.add_f64("V", nullptr, 0, 3);
  i64_zero_rows.add_i64("I", &int64_none, 1, 1);
  CHECK_EQ(support::call("test.sig_index_none_min_i64", i64_zero_rows.to_bytes()).status, 0);

  const int64_t i64_sentinel_before_invalid[2] = {int64_none, 1};
  gsp::Writer i64_bad_after_none;
  i64_bad_after_none.add_f64("V", one_vertex, 1, 3);
  i64_bad_after_none.add_i64("I", i64_sentinel_before_invalid, 2, 1);
  const support::Result i64_bad_after_none_result =
      support::call("test.sig_index_none_min_i64", i64_bad_after_none.to_bytes());
  CHECK_EQ(i64_bad_after_none_result.status, 3);
  CHECK(i64_bad_after_none_result.text().find("has the index 1") != std::string::npos);
}

TEST_CASE("signature.index_none_validates_ragged_input_values") {
  const double vertices[9] = {};
  const int32_t values[3] = {0, -1, 2};
  const int32_t offsets[4] = {0, 1, 2, 3};
  gsp::Writer valid;
  valid.add_f64("V", vertices, 3, 3);
  valid.add_i32("groups.values", values, 3, 1);
  valid.add_i32("groups.offsets", offsets, 4, 1);
  CHECK_EQ(support::call("test.sig_ragged_index_none", valid.to_bytes()).status, 0);

  const int32_t invalid_values[3] = {0, -2, 2};
  gsp::Writer invalid;
  invalid.add_f64("V", vertices, 3, 3);
  invalid.add_i32("groups.values", invalid_values, 3, 1);
  invalid.add_i32("groups.offsets", offsets, 4, 1);
  const support::Result result =
      support::call("test.sig_ragged_index_none", invalid.to_bytes());
  CHECK_EQ(result.status, 3);
  CHECK(result.text().find("has the index -2") != std::string::npos);
}

TEST_CASE("signature.index_none_validates_array_outputs") {
  const double vertices[9] = {};
  const int32_t faces[6] = {0, 1, 2, 1, 2, 0};
  gsp::Writer input;
  input.add_f64("M.V", vertices, 3, 3);
  input.add_i32("M.F", faces, 2, 3);
  CHECK_EQ(support::call("test.out_index_none_i32", input.to_bytes()).status, 0);

  const support::Result invalid_i32 =
      support::call("test.out_index_none_i32_bad", input.to_bytes());
  CHECK_EQ(invalid_i32.status, 4);
  CHECK(invalid_i32.text().find("has the index 2") != std::string::npos);

  gsp::Writer no_vertices;
  no_vertices.add_f64("V", nullptr, 0, 3);
  CHECK_EQ(support::call("test.out_index_none_i64", no_vertices.to_bytes()).status, 0);
  const support::Result invalid_i64 =
      support::call("test.out_index_none_i64_bad", no_vertices.to_bytes());
  CHECK_EQ(invalid_i64.status, 4);
  CHECK(invalid_i64.text().find("has the index -1") != std::string::npos);
}

TEST_CASE("signature.index_none_validates_ragged_output_values") {
  const double vertices[9] = {};
  gsp::Writer input;
  input.add_f64("V", vertices, 3, 3);
  CHECK_EQ(support::call("test.out_ragged_index_none", input.to_bytes()).status, 0);

  const support::Result invalid =
      support::call("test.out_ragged_index_none_bad", input.to_bytes());
  CHECK_EQ(invalid.status, 4);
  CHECK(invalid.text().find("has the index -2") != std::string::npos);
}

int main(int argc, char** argv) {
  return check::run(argc, argv);
}
