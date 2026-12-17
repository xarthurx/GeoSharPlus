// Tests of the writer and the reader: the round trip of each kind of value, and the byte
// layout of SPEC section 3.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

using support::Bytes;
using support::entry_field;
using support::get_u32;
using support::get_u64;

namespace {

// A bundle that was written by hand from SPEC section 3.
// clang-format off
const uint8_t kGolden[] = {
    // Header: magic, format version 1, 4 entries, reserved.
    'G', 'S', 'P', 'B', 1, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0,
    // Entry "a": name at 176, 1 byte, i32, 1 x 2, data at 184.
    0xB0, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0,
    1, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0xB8, 0, 0, 0, 0, 0, 0, 0,
    // Entry "s": name at 177, 1 byte, u8, 3 x 1, data at 192.
    0xB1, 0, 0, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0,
    3, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0xC0, 0, 0, 0, 0, 0, 0, 0,
    // Entry "bc": name at 178, 2 bytes, f64, 1 x 1, data at 200.
    0xB2, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0,
    1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0xC8, 0, 0, 0, 0, 0, 0, 0,
    // Entry "e": name at 180, 1 byte, f32, 0 x 2, data at 208. That is the bundle length.
    0xB4, 0, 0, 0, 1, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0xD0, 0, 0, 0, 0, 0, 0, 0,
    // The names "a", "s", "bc" and "e", then 3 bytes of padding.
    'a', 's', 'b', 'c', 'e', 0, 0, 0,
    // Data of "a": 1 and 2.
    1, 0, 0, 0, 2, 0, 0, 0,
    // Data of "s": "hey", then 5 bytes of padding.
    'h', 'e', 'y', 0, 0, 0, 0, 0,
    // Data of "bc": 1.5.
    0, 0, 0, 0, 0, 0, 0xF8, 0x3F,
};
// clang-format on

bool all_zero(const Bytes& bytes, size_t begin, size_t end) {
  return std::all_of(bytes.begin() + static_cast<std::ptrdiff_t>(begin),
                     bytes.begin() + static_cast<std::ptrdiff_t>(end),
                     [](uint8_t byte) { return byte == 0; });
}

template <class T>
std::vector<T> to_vector(const gsp::ArrayView<T>& view) {
  const auto span = view.span();
  return std::vector<T>(span.begin(), span.end());
}

// Checks the shape and each element of a view through each accessor.
template <class T>
void check_view(const gsp::ArrayView<T>& view,
                const std::vector<T>& values,
                size_t rows,
                size_t cols) {
  CHECK_EQ(view.rows, rows);
  CHECK_EQ(view.cols, cols);
  CHECK_EQ(view.size(), values.size());
  CHECK_EQ(view.span().size(), values.size());
  CHECK_EQ(reinterpret_cast<uintptr_t>(view.data) % 8, 0);
  bool same = view.size() == values.size();
  for (size_t r = 0; same && r < rows; ++r) {
    for (size_t c = 0; c < cols; ++c) {
      const T& value = values[r * cols + c];
      same = same && view(r, c) == value && view[r * cols + c] == value &&
             view.row(r)[c] == value && view.span()[r * cols + c] == value;
    }
    same = same && view.row(r).size() == cols;
  }
  CHECK(same);
}

}  // namespace

TEST_CASE("bundle.empty_bundle_has_16_bytes") {
  gsp::Writer writer;
  const Bytes bytes = writer.to_bytes();
  const Bytes expected = {'G', 'S', 'P', 'B', 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  CHECK(bytes == expected);
  CHECK_EQ(writer.byte_size(), 16);

  const gsp::Reader reader(bytes.data(), bytes.size());
  CHECK(reader.names().empty());
  CHECK(reader.entries().empty());
  CHECK(!reader.has("x"));
}

TEST_CASE("bundle.golden_bytes") {
  gsp::Writer writer;
  const int32_t a[2] = {1, 2};
  writer.add_i32("a", a, 1, 2);
  writer.add_str("s", "hey");
  writer.add_scalar("bc", 1.5);
  writer.add_f32("e", nullptr, 0, 2);
  const Bytes bytes = writer.to_bytes();
  const Bytes golden(std::begin(kGolden), std::end(kGolden));
  CHECK_EQ(golden.size(), 208);
  CHECK_EQ(bytes.size(), 208);
  CHECK(bytes == golden);

  // The reader gives the values of the bytes that were written by hand.
  const gsp::Reader reader(golden.data(), golden.size());
  CHECK(reader.names() == (std::vector<std::string>{"a", "s", "bc", "e"}));
  CHECK(to_vector(reader.i32("a", 2)) == (std::vector<int32_t>{1, 2}));
  CHECK_EQ(reader.i32("a").rows, 1);
  CHECK_EQ(reader.str("s"), "hey");
  CHECK_EQ(reader.scalar<double>("bc"), 1.5);
  CHECK_EQ(reader.f32("e", 2).rows, 0);
}

TEST_CASE("bundle.layout_follows_the_spec") {
  const std::vector<support::Spec> specs = support::sample_specs();
  const Bytes bytes = support::build(specs);

  // The header.
  CHECK(std::memcmp(bytes.data(), "GSPB", 4) == 0);
  CHECK_EQ(get_u32(bytes, 4), 1);
  CHECK_EQ(get_u32(bytes, 8), specs.size());
  CHECK_EQ(get_u32(bytes, 12), 0);
  CHECK_EQ(bytes.size() % 8, 0);

  // The names follow the entry table in entry order. They have no terminators.
  size_t name_cursor = 16 + 40 * specs.size();
  for (size_t i = 0; i < specs.size(); ++i) {
    const std::string& name = specs[i].name;
    CHECK_EQ(get_u32(bytes, entry_field(i, support::kNameOff)), name_cursor);
    CHECK_EQ(get_u32(bytes, entry_field(i, support::kNameLen)), name.size());
    CHECK(std::memcmp(bytes.data() + name_cursor, name.data(), name.size()) == 0);
    name_cursor += name.size();
  }

  // The data blocks follow the names in entry order. Each block starts at a multiple
  // of 8. The gaps are zero.
  size_t data_cursor = support::align8(name_cursor);
  CHECK(all_zero(bytes, name_cursor, data_cursor));
  for (size_t i = 0; i < specs.size(); ++i) {
    const support::Spec& spec = specs[i];
    const size_t size = spec.rows * spec.cols * support::element_size(spec.dtype);
    const Bytes expected = support::pattern(i, size);
    CHECK_EQ(get_u32(bytes, entry_field(i, support::kDType)), static_cast<uint32_t>(spec.dtype));
    CHECK_EQ(get_u32(bytes, entry_field(i, support::kReserved)), 0);
    CHECK_EQ(get_u64(bytes, entry_field(i, support::kRows)), spec.rows);
    CHECK_EQ(get_u64(bytes, entry_field(i, support::kCols)), spec.cols);
    CHECK_EQ(get_u64(bytes, entry_field(i, support::kDataOff)), data_cursor);
    CHECK_EQ(data_cursor % 8, 0);
    CHECK(size == 0 || std::memcmp(bytes.data() + data_cursor, expected.data(), size) == 0);
    CHECK(all_zero(bytes, data_cursor + size, support::align8(data_cursor + size)));
    data_cursor = support::align8(data_cursor + size);
  }
  // The last entry is empty. Its data offset is the bundle length.
  CHECK_EQ(data_cursor, bytes.size());
}

TEST_CASE("bundle.round_trip_of_each_dtype") {
  const std::vector<double> f64 = {0.0, -1.5, 3.25, 1e300, -1e-300, 6.0};
  const std::vector<int32_t> i32 = {0, -1, std::numeric_limits<int32_t>::max(),
                                    std::numeric_limits<int32_t>::min(), 5, 6};
  const std::vector<uint8_t> u8 = {0, 1, 127, 128, 255, 6};
  const std::vector<int64_t> i64 = {0, -1, std::numeric_limits<int64_t>::max(),
                                    std::numeric_limits<int64_t>::min(), 5, 6};
  const std::vector<float> f32 = {0.0f, -1.5f, 3.25f, 1e30f, -1e-30f, 6.0f};

  gsp::Writer writer;
  writer.add_f64("f64", f64.data(), 2, 3);
  writer.add_i32("i32", i32.data(), 3, 2);
  writer.add_u8("u8", u8.data(), 6, 1);
  writer.add_i64("i64", i64.data(), 1, 6);
  writer.add_f32("f32", f32.data(), 2, 3);
  writer.add_array<double>("f64.generic", f64.data(), 3, 2);
  writer.add_raw("i32.raw", gsp::DType::I32, i32.data(), 6, 1);

  const Bytes bytes = writer.to_bytes();
  const gsp::Reader reader(bytes.data(), bytes.size());
  check_view(reader.f64("f64"), f64, 2, 3);
  check_view(reader.f64("f64", 3), f64, 2, 3);
  check_view(reader.i32("i32", 2), i32, 3, 2);
  check_view(reader.u8("u8", 1), u8, 6, 1);
  check_view(reader.i64("i64", 6), i64, 1, 6);
  check_view(reader.f32("f32", 3), f32, 2, 3);
  check_view(reader.array<double>("f64.generic", 2), f64, 3, 2);
  check_view(reader.array<int32_t>("i32.raw"), i32, 6, 1);

  const std::vector<gsp::Reader::Entry>& entries = reader.entries();
  CHECK_EQ(entries.size(), 7);
  CHECK(entries[0].name == "f64" && entries[0].dtype == gsp::DType::F64);
  CHECK(entries[1].name == "i32" && entries[1].dtype == gsp::DType::I32);
  CHECK(entries[2].name == "u8" && entries[2].dtype == gsp::DType::U8);
  CHECK(entries[3].name == "i64" && entries[3].dtype == gsp::DType::I64);
  CHECK(entries[4].name == "f32" && entries[4].dtype == gsp::DType::F32);
}

TEST_CASE("bundle.special_float_values_keep_their_bits") {
  // Positive infinity, negative infinity, a quiet NaN, a NaN with a payload, -0.0.
  const uint64_t bits[5] = {0x7FF0000000000000u, 0xFFF0000000000000u, 0x7FF8000000000000u,
                            0x7FF4000000000123u, 0x8000000000000000u};
  double values[5];
  std::memcpy(values, bits, sizeof(bits));
  gsp::Writer writer;
  writer.add_f64("special", values, 5, 1);
  const Bytes bytes = writer.to_bytes();
  const gsp::Reader reader(bytes.data(), bytes.size());
  CHECK(std::memcmp(reader.f64("special", 1).data, bits, sizeof(bits)) == 0);
}

TEST_CASE("bundle.scalars") {
  gsp::Writer writer;
  writer.add_scalar("f64", 2.5);
  writer.add_scalar("f32", 1.25f);
  writer.add_scalar("i32", int32_t{-7});
  writer.add_scalar("i64", int64_t{1} << 40);
  writer.add_scalar("true", true);
  writer.add_scalar("false", false);
  const Bytes bytes = writer.to_bytes();
  const gsp::Reader reader(bytes.data(), bytes.size());

  CHECK_EQ(reader.scalar<double>("f64"), 2.5);
  CHECK_EQ(reader.scalar<float>("f32"), 1.25f);
  CHECK_EQ(reader.scalar<int32_t>("i32"), -7);
  CHECK_EQ(reader.scalar<int64_t>("i64"), int64_t{1} << 40);
  CHECK_EQ(reader.scalar<bool>("true"), true);
  CHECK_EQ(reader.scalar<bool>("false"), false);

  // A scalar is a 1 x 1 array. A bool is a u8 array with the value 0 or 1.
  const gsp::DType dtypes[6] = {gsp::DType::F64, gsp::DType::F32, gsp::DType::I32,
                                gsp::DType::I64, gsp::DType::U8,  gsp::DType::U8};
  for (size_t i = 0; i < 6; ++i) {
    const gsp::Reader::Entry& entry = reader.entries()[i];
    CHECK(entry.dtype == dtypes[i] && entry.rows == 1 && entry.cols == 1);
  }
  CHECK_EQ(reader.u8("true", 1)(0, 0), 1);
  CHECK_EQ(reader.u8("false", 1)(0, 0), 0);

  // scalar_or returns the fallback only if the name is absent.
  CHECK_EQ(reader.scalar_or<double>("f64", 9.0), 2.5);
  CHECK_EQ(reader.scalar_or<double>("absent", 9.0), 9.0);
  CHECK_EQ(reader.scalar_or<float>("f32", 0.0f), 1.25f);
  CHECK_EQ(reader.scalar_or("absent", 0.5f), 0.5f);
  CHECK_EQ(reader.scalar_or("i32", int32_t{3}), -7);
  CHECK_EQ(reader.scalar_or("absent", int32_t{3}), 3);
  CHECK_EQ(reader.scalar_or<int64_t>("i64", 0), int64_t{1} << 40);
  CHECK_EQ(reader.scalar_or<int64_t>("absent", -2), -2);
  CHECK_EQ(reader.scalar_or("false", true), false);
  CHECK_EQ(reader.scalar_or("absent", true), true);
}

TEST_CASE("bundle.strings") {
  // German, Chinese and an emoji as UTF-8 bytes.
  const std::string utf8 = "gr\xC3\xBC\xC3\x9F dich, \xE4\xB8\x96\xE7\x95\x8C \xF0\x9F\x8C\x8D";
  const std::string with_nul("a\0b", 3);
  const std::string long_text(1000, 'x');

  gsp::Writer writer;
  writer.add_str("empty", "");
  writer.add_str("ascii", "hello");
  writer.add_str("utf8", utf8);
  writer.add_str("nul", with_nul);
  writer.add_str("long", long_text);
  writer.add_str("default_view", std::string_view());
  const Bytes bytes = writer.to_bytes();
  const gsp::Reader reader(bytes.data(), bytes.size());

  CHECK_EQ(reader.str("empty"), "");
  CHECK_EQ(reader.str("ascii"), "hello");
  CHECK_EQ(reader.str("utf8"), utf8);
  CHECK_EQ(reader.str("nul"), with_nul);
  CHECK_EQ(reader.str("long"), long_text);
  CHECK_EQ(reader.str("default_view"), "");

  // A string is a u8 array with n rows and 1 column. It has no terminator.
  CHECK_EQ(reader.u8("empty", 1).rows, 0);
  CHECK_EQ(reader.u8("ascii", 1).rows, 5);
  CHECK_EQ(reader.u8("utf8", 1).rows, utf8.size());
  CHECK_EQ(reader.u8("nul", 1).rows, 3);
  CHECK_EQ(reader.u8("long", 1).rows, 1000);
}

TEST_CASE("bundle.ragged_lists") {
  using Lists = std::vector<std::vector<int32_t>>;
  const Lists lists = {{1, 2, 3}, {}, {-4}, {}, {5, 6}};
  const Lists none = {};
  const Lists only_empty = {{}, {}, {}};

  gsp::Writer writer;
  writer.add_ragged_i32("lists", lists);
  writer.add_ragged_i32("none", none);
  writer.add_ragged_i32("only_empty", only_empty);
  const Bytes bytes = writer.to_bytes();
  const gsp::Reader reader(bytes.data(), bytes.size());

  CHECK(reader.ragged_i32("lists") == lists);
  CHECK(reader.ragged_i32("none") == none);
  CHECK(reader.ragged_i32("only_empty") == only_empty);

  // SPEC section 4: all values end to end, and k + 1 offsets for k lists.
  CHECK(to_vector(reader.i32("lists.values", 1)) == (std::vector<int32_t>{1, 2, 3, -4, 5, 6}));
  CHECK(to_vector(reader.i32("lists.offsets", 1)) == (std::vector<int32_t>{0, 3, 3, 4, 4, 6}));
  CHECK_EQ(reader.i32("none.values", 1).rows, 0);
  CHECK(to_vector(reader.i32("none.offsets", 1)) == (std::vector<int32_t>{0}));
  CHECK_EQ(reader.i32("only_empty.values", 1).rows, 0);
  CHECK(to_vector(reader.i32("only_empty.offsets", 1)) == (std::vector<int32_t>{0, 0, 0, 0}));
}

TEST_CASE("bundle.zero_size_arrays") {
  gsp::Writer writer;
  const double one = 1.0;
  writer.add_f64("rows0", nullptr, 0, 3);
  writer.add_f64("one", &one, 1, 1);
  writer.add_i32("cols0", nullptr, 4, 0);
  writer.add_u8("both0", nullptr, 0, 0);
  CHECK(writer.alloc_i64("alloc0", 0, 2) != nullptr);
  writer.add_f32("last0", nullptr, 0, 5);
  const Bytes bytes = writer.to_bytes();

  // Only "one" has data. An empty array has the data offset of the next block. For the
  // last array, that is the bundle length.
  const size_t data = support::align8(16 + 40 * 6 + 5 + 3 + 5 + 5 + 6 + 5);
  CHECK_EQ(bytes.size(), data + 8);
  const size_t expected_offsets[6] = {data, data, data + 8, data + 8, data + 8, data + 8};
  for (size_t i = 0; i < 6; ++i) {
    CHECK_EQ(get_u64(bytes, entry_field(i, support::kDataOff)), expected_offsets[i]);
  }

  const gsp::Reader reader(bytes.data(), bytes.size());
  CHECK(reader.f64("rows0", 3).rows == 0 && reader.f64("rows0").size() == 0);
  CHECK(reader.i32("cols0").rows == 4 && reader.i32("cols0").cols == 0);
  CHECK(reader.i32("cols0").size() == 0 && reader.i32("cols0").span().empty());
  CHECK(reader.u8("both0").rows == 0 && reader.u8("both0").cols == 0);
  CHECK(reader.i64("alloc0", 2).rows == 0);
  CHECK(reader.f32("last0", 5).rows == 0);
  CHECK_EQ(reader.scalar<double>("one"), 1.0);
}

TEST_CASE("bundle.many_entries") {
  const gsp::DType dtypes[5] = {gsp::DType::F64, gsp::DType::I32, gsp::DType::U8, gsp::DType::I64,
                                gsp::DType::F32};
  std::vector<support::Spec> specs;
  for (size_t i = 0; i < 1000; ++i) {
    specs.push_back({"entry_" + std::to_string(i), dtypes[i % 5], i % 4, i % 3});
  }
  const Bytes bytes = support::build(specs);
  const gsp::Reader reader(bytes.data(), bytes.size());

  const std::vector<std::string> names = reader.names();
  CHECK_EQ(reader.entries().size(), 1000);
  CHECK_EQ(names.size(), 1000);
  bool same = names.size() == specs.size();
  for (size_t i = 0; same && i < specs.size(); ++i) {
    const gsp::Reader::Entry& entry = reader.entries()[i];
    const size_t size = specs[i].rows * specs[i].cols * support::element_size(specs[i].dtype);
    const Bytes expected = support::pattern(i, size);
    same = names[i] == specs[i].name && entry.name == specs[i].name && reader.has(names[i]) &&
           entry.dtype == specs[i].dtype && entry.rows == specs[i].rows &&
           entry.cols == specs[i].cols &&
           (size == 0 || std::memcmp(entry.data, expected.data(), size) == 0);
  }
  CHECK(same);
  CHECK(!reader.has("entry_1000"));
  CHECK(!reader.has("entry_"));
  CHECK_EQ(reader.i32("entry_501").rows, 1);
}

TEST_CASE("bundle.alloc_storage_is_zero_and_stays_valid") {
  gsp::Writer writer;
  double* first = writer.alloc_f64("first", 2, 2);
  CHECK(first[0] == 0.0 && first[1] == 0.0 && first[2] == 0.0 && first[3] == 0.0);
  CHECK_EQ(reinterpret_cast<uintptr_t>(first) % 8, 0);

  // More entries make the writer grow. The first pointer stays valid.
  std::vector<int32_t*> blocks;
  for (int32_t i = 0; i < 200; ++i) {
    blocks.push_back(writer.alloc_i32("block_" + std::to_string(i), 1, 3));
  }
  first[0] = 1.0;
  first[3] = 4.0;
  for (int32_t i = 0; i < 200; ++i) {
    blocks[static_cast<size_t>(i)][2] = i;
  }
  writer.alloc_u8("u8", 3, 1)[1] = 9;
  *writer.alloc_i64("i64", 1, 1) = -5;
  writer.alloc_f32("f32", 1, 2)[1] = 0.5f;
  *writer.alloc_array<double>("generic", 1, 1) = 8.0;

  const Bytes bytes = writer.to_bytes();
  const gsp::Reader reader(bytes.data(), bytes.size());
  CHECK(to_vector(reader.f64("first", 2)) == (std::vector<double>{1.0, 0.0, 0.0, 4.0}));
  bool same = true;
  for (int32_t i = 0; i < 200; ++i) {
    const auto block = reader.i32("block_" + std::to_string(i), 3);
    same = same && block.rows == 1 && block(0, 0) == 0 && block(0, 1) == 0 && block(0, 2) == i;
  }
  CHECK(same);
  CHECK(to_vector(reader.u8("u8", 1)) == (std::vector<uint8_t>{0, 9, 0}));
  CHECK_EQ(reader.scalar<int64_t>("i64"), -5);
  CHECK(to_vector(reader.f32("f32", 2)) == (std::vector<float>{0.0f, 0.5f}));
  CHECK_EQ(reader.scalar<double>("generic"), 8.0);
}

TEST_CASE("bundle.writer_errors") {
  gsp::Writer writer;
  writer.add_scalar("a", 1.0);
  CHECK_THROWS(writer.add_scalar("a", 2.0), gsp::Error, "output \"a\" was added two times");
  CHECK_THROWS(writer.alloc_i32("a", 1, 1), gsp::Error, "programming error");
  CHECK_THROWS(writer.add_str("", "x"), gsp::Error, "1 to 255 bytes");
  CHECK_THROWS(writer.add_str(std::string(256, 'n'), "x"), gsp::Error, "1 to 255 bytes");
  writer.add_str(std::string(255, 'n'), "x");
  CHECK_THROWS(writer.add_f64("null", nullptr, 1, 1), gsp::Error, "NULL data pointer");

  // A shape that overflows 64 bits is an error. The writer does not allocate.
  const size_t big = size_t{1} << 62;
  CHECK_THROWS(writer.alloc_f64("big", big, 8), gsp::Error, "too large");
  CHECK_THROWS(writer.alloc_u8("big", big, big), gsp::Error, "too large");
  CHECK_THROWS(writer.alloc_f64("big", big, 1), gsp::Error, "too large");

  // A list of integer lists uses the names <name>.values and <name>.offsets.
  writer.add_scalar("r.offsets", int32_t{0});
  CHECK_THROWS(writer.add_ragged_i32("r", {{1}}), gsp::Error, "two times");
  CHECK_THROWS(writer.add_ragged_i32(std::string(250, 'r'), {}), gsp::Error, "1 to 255 bytes");

  // The writer is still usable. It has "a", the long name, "r.offsets" and "r.values".
  const Bytes bytes = writer.to_bytes();
  const gsp::Reader reader(bytes.data(), bytes.size());
  CHECK_EQ(reader.entries().size(), 4);
  CHECK_EQ(reader.scalar<double>("a"), 1.0);
  CHECK_EQ(reader.str(std::string(255, 'n')), "x");
}

TEST_CASE("bundle.write_to_fills_each_gap") {
  gsp::Writer writer;
  support::fill(writer, support::sample_specs());
  const Bytes expected = writer.to_bytes();
  const uint64_t size = writer.byte_size();
  CHECK_EQ(size, expected.size());

  // The buffer starts with a byte that is not zero. write_to must write each byte of the
  // bundle and no byte after it.
  Bytes buffer(size + 16, 0xEE);
  writer.write_to(buffer.data());
  CHECK(std::equal(expected.begin(), expected.end(), buffer.begin()));
  CHECK(std::all_of(buffer.begin() + static_cast<std::ptrdiff_t>(size), buffer.end(),
                    [](uint8_t byte) { return byte == 0xEE; }));
}
