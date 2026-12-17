// Tests of the reader accessors: the errors for a missing array and for a wrong type or
// shape, an input with no bundle, and an input pointer that is not aligned.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

using support::Bytes;

namespace {

// A bundle with one array of each dtype, a scalar, a string and a list of integer lists.
Bytes mixed_bundle() {
  gsp::Writer writer;
  const double v[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
  const int32_t f[6] = {0, 1, 2, 2, 1, 3};
  const uint8_t mask[2] = {1, 0};
  const int64_t ids[3] = {10, 20, 30};
  const float weights[4] = {0.5f, 1.5f, 2.5f, 3.5f};
  writer.add_f64("V", v, 4, 3);
  writer.add_i32("F", f, 2, 3);
  writer.add_u8("mask", mask, 2, 1);
  writer.add_i64("ids", ids, 3, 1);
  writer.add_f32("weights", weights, 2, 2);
  writer.add_scalar("count", int32_t{4});
  writer.add_scalar("flag", true);
  writer.add_str("label", "mesh");
  writer.add_ragged_i32("groups", {{0, 1}, {}, {2}});
  return writer.to_bytes();
}

// Builds a list of integer lists by hand from its two arrays.
Bytes ragged_bundle(const std::vector<int32_t>& values, const std::vector<int32_t>& offsets) {
  gsp::Writer writer;
  writer.add_i32("r.values", values.data(), values.size(), 1);
  writer.add_i32("r.offsets", offsets.data(), offsets.size(), 1);
  return writer.to_bytes();
}

}  // namespace

TEST_CASE("reader.no_input_bundle") {
  // A length of 0 means that there is no bundle. The pointer can be NULL.
  const gsp::Reader null_reader(nullptr, 0);
  CHECK(null_reader.names().empty());
  CHECK(null_reader.entries().empty());
  CHECK(!null_reader.has("V"));
  CHECK_THROWS(null_reader.f64("V"), gsp::BadInput, "input \"V\" is missing (the input has no arrays)");
  CHECK_EQ(null_reader.scalar_or<double>("tolerance", 0.5), 0.5);

  const uint8_t byte = 0;
  const gsp::Reader empty_reader(&byte, 0);
  CHECK(empty_reader.names().empty());

  // A NULL pointer with a length is an error.
  CHECK_THROWS(gsp::Reader(nullptr, 16), gsp::BadInput, "the input pointer is NULL");
}

TEST_CASE("reader.names_and_has") {
  const Bytes bundle = mixed_bundle();
  const gsp::Reader reader(bundle.data(), bundle.size());
  const std::vector<std::string> expected = {"V",    "F",     "mask",          "ids",          "weights",
                                             "count", "flag", "label", "groups.values", "groups.offsets"};
  CHECK(reader.names() == expected);
  for (const std::string& name : expected) {
    CHECK(reader.has(name));
  }
  CHECK(!reader.has("v"));
  CHECK(!reader.has("groups"));
  CHECK(!reader.has(""));
  CHECK(!reader.has("V "));
}

TEST_CASE("reader.missing_name_lists_the_available_names") {
  const Bytes bundle = mixed_bundle();
  const gsp::Reader reader(bundle.data(), bundle.size());
  const char* all_names =
      "input \"N\" is missing (the input has \"V\", \"F\", \"mask\", \"ids\", \"weights\", "
      "\"count\", \"flag\", \"label\", \"groups.values\", \"groups.offsets\")";
  CHECK_THROWS(reader.f64("N", 3), gsp::BadInput, all_names);
  CHECK_THROWS(reader.i32("N"), gsp::BadInput, all_names);
  CHECK_THROWS(reader.u8("N"), gsp::BadInput, all_names);
  CHECK_THROWS(reader.i64("N"), gsp::BadInput, all_names);
  CHECK_THROWS(reader.f32("N"), gsp::BadInput, all_names);
  CHECK_THROWS(reader.array<double>("N"), gsp::BadInput, all_names);
  CHECK_THROWS(reader.scalar<double>("N"), gsp::BadInput, all_names);
  CHECK_THROWS(reader.str("N"), gsp::BadInput, all_names);
  CHECK_THROWS(reader.ragged_i32("N"), gsp::BadInput, "input \"N.values\" is missing");

  // A long list of names stops after 20 names.
  std::vector<support::Spec> specs;
  for (size_t i = 0; i < 25; ++i) {
    specs.push_back({"n" + std::to_string(i), gsp::DType::U8, 0, 0});
  }
  const Bytes many = support::build(specs);
  const gsp::Reader many_reader(many.data(), many.size());
  CHECK_THROWS(many_reader.f64("x"), gsp::BadInput, "\"n19\" and 5 more)");
}

TEST_CASE("reader.wrong_dtype") {
  const Bytes bundle = mixed_bundle();
  const gsp::Reader reader(bundle.data(), bundle.size());
  CHECK_THROWS(reader.i32("V"), gsp::BadInput,
               "input \"V\" must have the type i32, but it has the type f64");
  CHECK_THROWS(reader.f64("F"), gsp::BadInput,
               "input \"F\" must have the type f64, but it has the type i32");
  CHECK_THROWS(reader.f32("V"), gsp::BadInput, "must have the type f32, but it has the type f64");
  CHECK_THROWS(reader.i64("F"), gsp::BadInput, "must have the type i64, but it has the type i32");
  CHECK_THROWS(reader.u8("ids"), gsp::BadInput, "must have the type u8, but it has the type i64");
  CHECK_THROWS(reader.f64("weights"), gsp::BadInput, "but it has the type f32");
  CHECK_THROWS(reader.i32("mask"), gsp::BadInput, "but it has the type u8");
  CHECK_THROWS(reader.array<float>("ids"), gsp::BadInput, "must have the type f32");
  // The type is checked before the column count.
  CHECK_THROWS(reader.i32("V", 7), gsp::BadInput, "must have the type i32");
}

TEST_CASE("reader.wrong_column_count") {
  const Bytes bundle = mixed_bundle();
  const gsp::Reader reader(bundle.data(), bundle.size());
  CHECK_THROWS(reader.f64("V", 2), gsp::BadInput,
               "input \"V\" must have 2 columns, but its shape is 4 x 3");
  CHECK_THROWS(reader.f64("V", 4), gsp::BadInput, "must have 4 columns, but its shape is 4 x 3");
  CHECK_THROWS(reader.i32("F", 1), gsp::BadInput,
               "input \"F\" must have 1 column, but its shape is 2 x 3");
  CHECK_THROWS(reader.f32("weights", 3), gsp::BadInput, "its shape is 2 x 2");
  CHECK_THROWS(reader.u8("mask", 2), gsp::BadInput, "its shape is 2 x 1");
  CHECK_THROWS(reader.i64("ids", 3), gsp::BadInput, "its shape is 3 x 1");

  // A column count of 0 accepts each shape.
  CHECK_EQ(reader.f64("V").cols, 3);
  CHECK_EQ(reader.f64("V", 0).rows, 4);
  CHECK_EQ(reader.f64("V", 3).rows, 4);
}

TEST_CASE("reader.scalar_errors") {
  const Bytes bundle = mixed_bundle();
  const gsp::Reader reader(bundle.data(), bundle.size());
  CHECK_EQ(reader.scalar<int32_t>("count"), 4);
  CHECK_EQ(reader.scalar<bool>("flag"), true);

  // The array must have the type of the scalar.
  CHECK_THROWS(reader.scalar<double>("count"), gsp::BadInput,
               "input \"count\" must have the type f64, but it has the type i32");
  CHECK_THROWS(reader.scalar<int64_t>("count"), gsp::BadInput, "must have the type i64");
  CHECK_THROWS(reader.scalar<float>("count"), gsp::BadInput, "must have the type f32");
  CHECK_THROWS(reader.scalar<bool>("count"), gsp::BadInput, "must have the type u8");
  CHECK_THROWS(reader.scalar<int32_t>("flag"), gsp::BadInput, "must have the type i32");

  // The array must have the shape 1 x 1.
  CHECK_THROWS(reader.scalar<double>("V"), gsp::BadInput,
               "input \"V\" must be a scalar (a 1 x 1 array), but its shape is 4 x 3");
  CHECK_THROWS(reader.scalar<bool>("mask"), gsp::BadInput, "its shape is 2 x 1");
  CHECK_THROWS(reader.scalar<int64_t>("ids"), gsp::BadInput, "its shape is 3 x 1");
  CHECK_THROWS(reader.scalar<float>("weights"), gsp::BadInput, "its shape is 2 x 2");
  CHECK_THROWS(reader.scalar<int32_t>("groups.values"), gsp::BadInput, "its shape is 3 x 1");

  // scalar_or uses the fallback only for an absent name.
  CHECK_EQ(reader.scalar_or<int32_t>("absent", 9), 9);
  CHECK_EQ(reader.scalar_or<int32_t>("count", 9), 4);
  CHECK_THROWS(reader.scalar_or<double>("count", 1.0), gsp::BadInput, "must have the type f64");
  CHECK_THROWS(reader.scalar_or<double>("V", 1.0), gsp::BadInput, "must be a scalar");

  // An array with no elements is not a scalar.
  gsp::Writer writer;
  writer.add_f64("none", nullptr, 0, 0);
  writer.add_f64("row", nullptr, 1, 0);
  const uint8_t two = 2;
  writer.add_u8("two", &two, 1, 1);
  const Bytes more = writer.to_bytes();
  const gsp::Reader more_reader(more.data(), more.size());
  CHECK_THROWS(more_reader.scalar<double>("none"), gsp::BadInput, "its shape is 0 x 0");
  CHECK_THROWS(more_reader.scalar<double>("row"), gsp::BadInput, "its shape is 1 x 0");
  // Each u8 value that is not 0 is true.
  CHECK_EQ(more_reader.scalar<bool>("two"), true);
}

TEST_CASE("reader.string_errors") {
  const Bytes bundle = mixed_bundle();
  const gsp::Reader reader(bundle.data(), bundle.size());
  CHECK_EQ(reader.str("label"), "mesh");
  CHECK_THROWS(reader.str("count"), gsp::BadInput,
               "input \"count\" must have the type u8, but it has the type i32");

  gsp::Writer writer;
  const uint8_t text[4] = {'a', 'b', 'c', 'd'};
  writer.add_u8("square", text, 2, 2);
  writer.add_u8("row", text, 1, 4);
  writer.add_u8("column", text, 4, 1);
  writer.add_u8("no_columns", nullptr, 0, 0);
  const Bytes more = writer.to_bytes();
  const gsp::Reader more_reader(more.data(), more.size());
  CHECK_THROWS(more_reader.str("square"), gsp::BadInput,
               "input \"square\" must be a string (an n x 1 array), but its shape is 2 x 2");
  CHECK_THROWS(more_reader.str("row"), gsp::BadInput, "its shape is 1 x 4");
  CHECK_THROWS(more_reader.str("no_columns"), gsp::BadInput, "its shape is 0 x 0");
  CHECK_EQ(more_reader.str("column"), "abcd");
}

TEST_CASE("reader.ragged_errors") {
  {
    const Bytes bundle = mixed_bundle();
    const gsp::Reader reader(bundle.data(), bundle.size());
    const std::vector<std::vector<int32_t>> expected = {{0, 1}, {}, {2}};
    CHECK(reader.ragged_i32("groups") == expected);
    CHECK_THROWS(reader.ragged_i32("label"), gsp::BadInput, "input \"label.values\" is missing");
  }
  {
    // The offsets are missing.
    gsp::Writer writer;
    writer.add_i32("r.values", nullptr, 0, 1);
    const Bytes bundle = writer.to_bytes();
    const gsp::Reader reader(bundle.data(), bundle.size());
    CHECK_THROWS(reader.ragged_i32("r"), gsp::BadInput, "input \"r.offsets\" is missing");
  }
  {
    // The values have a wrong type.
    gsp::Writer writer;
    writer.add_f64("r.values", nullptr, 0, 1);
    writer.add_scalar("r.offsets", int32_t{0});
    const Bytes bundle = writer.to_bytes();
    const gsp::Reader reader(bundle.data(), bundle.size());
    CHECK_THROWS(reader.ragged_i32("r"), gsp::BadInput, "input \"r.values\" must have the type i32");
  }

  const auto rejected = [](const std::vector<int32_t>& values, const std::vector<int32_t>& offsets,
                           const char* text) {
    const Bytes bundle = ragged_bundle(values, offsets);
    const gsp::Reader reader(bundle.data(), bundle.size());
    CHECK_THROWS(reader.ragged_i32("r"), gsp::BadInput, text);
  };
  rejected({1, 2, 3}, {}, "input \"r.offsets\" must have one value or more");
  rejected({1, 2, 3}, {1, 3},
           "must start with 0, but it has the value 1 at row 0, column 0");
  rejected({1, 2, 3}, {-1, 3},
           "must start with 0, but it has the value -1 at row 0, column 0");
  rejected({1, 2, 3}, {0, 2, 1, 3},
           "must not decrease, but it has the value 1 at row 2, column 0, which is less than "
           "the previous value 2 at row 1, column 0");
  rejected({1, 2, 3}, {0, 2, -5, 3},
           "must not decrease, but it has the value -5 at row 2, column 0, which is less than "
           "the previous value 2 at row 1, column 0");
  rejected({1, 2, 3}, {0, 2},
           "must end with the value count of \"r.values\" (3), but it ends with the value 2 at "
           "row 1, column 0");
  rejected({1, 2, 3}, {0, 4}, "but it ends with the value 4 at row 1, column 0");
  rejected({1, 2, 3}, {0}, "but it ends with the value 0 at row 0, column 0");
  rejected({}, {0, 1},
           "must end with the value count of \"r.values\" (0), but it ends with the value 1 at "
           "row 1, column 0");
  rejected({1}, {0, 2147483647},
           "but it ends with the value 2147483647 at row 1, column 0");

  // Valid lists.
  const Bytes bundle = ragged_bundle({1, 2, 3}, {0, 0, 3, 3});
  const gsp::Reader reader(bundle.data(), bundle.size());
  const std::vector<std::vector<int32_t>> expected = {{}, {1, 2, 3}, {}};
  CHECK(reader.ragged_i32("r") == expected);
}

TEST_CASE("reader.unaligned_input") {
  const Bytes bundle = mixed_bundle();
  const gsp::Reader aligned(bundle.data(), bundle.size());

  // Put the bundle at each of the 7 addresses that are not a multiple of 8.
  Bytes storage(bundle.size() + 16);
  const size_t base = (8 - reinterpret_cast<uintptr_t>(storage.data()) % 8) % 8;
  for (size_t shift = 1; shift < 8; ++shift) {
    uint8_t* start = storage.data() + base + shift;
    std::memcpy(start, bundle.data(), bundle.size());
    CHECK(reinterpret_cast<uintptr_t>(start) % 8 != 0);

    const gsp::Reader reader(start, bundle.size());
    CHECK(support::same_entries(aligned, reader));
    CHECK_EQ(reader.f64("V", 3)(3, 2), 11.0);
    CHECK_EQ(reader.i32("F", 3)(1, 2), 3);
    CHECK_EQ(reader.scalar<int32_t>("count"), 4);
    CHECK_EQ(reader.str("label"), "mesh");

    // The views are aligned. They point to the copy of the reader, not to the input.
    for (const gsp::Reader::Entry& entry : reader.entries()) {
      const auto* data = static_cast<const uint8_t*>(entry.data);
      CHECK_EQ(reinterpret_cast<uintptr_t>(data) % 8, 0);
      CHECK(data < storage.data() || data >= storage.data() + storage.size());
    }

    // gsp_call accepts the same pointer.
    const support::Result echo = support::call("gsp.echo", start, bundle.size());
    CHECK_EQ(echo.status, 0);
    CHECK(echo.bytes == bundle);
  }

  // An aligned input is not copied: the views point into the input.
  const auto* first = static_cast<const uint8_t*>(aligned.entries()[0].data);
  CHECK(first >= bundle.data() && first < bundle.data() + bundle.size());
}
