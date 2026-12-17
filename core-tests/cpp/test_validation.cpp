// Tests of the validation rules of SPEC section 3. Each test changes one field of a valid
// bundle by hand. The reader must reject the result, and gsp_call must return BAD_INPUT.
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

using support::Bytes;
using support::entry_field;
using support::put_u32;
using support::put_u64;

namespace {

constexpr uint64_t kMaxU64 = std::numeric_limits<uint64_t>::max();

// A valid bundle with two entries. Its layout:
//   entry 0: "ab", i32, 2 x 2, name at 96, data at 104 (16 bytes)
//   entry 1: "c",  f64, 1 x 1, name at 98, data at 120 (8 bytes)
//   length: 128
Bytes valid_bundle() {
  gsp::Writer writer;
  const int32_t ab[4] = {1, 2, 3, 4};
  writer.add_i32("ab", ab, 2, 2);
  writer.add_scalar("c", 2.5);
  return writer.to_bytes();
}

// Returns the valid bundle with one 32-bit field of an entry changed.
Bytes with_u32(size_t entry, support::Field field, uint32_t value) {
  Bytes bundle = valid_bundle();
  put_u32(bundle, entry_field(entry, field), value);
  return bundle;
}

// Returns the valid bundle with one 64-bit field of an entry changed.
Bytes with_u64(size_t entry, support::Field field, uint64_t value) {
  Bytes bundle = valid_bundle();
  put_u64(bundle, entry_field(entry, field), value);
  return bundle;
}

bool accepted(const Bytes& bundle) {
  try {
    const gsp::Reader reader(bundle.data(), bundle.size());
    return support::call("gsp.echo", bundle).status == 0;
  } catch (const gsp::BadInput&) {
    return false;
  }
}

}  // namespace

// Checks that the reader throws BadInput with TEXT in the message, and that gsp_call
// returns status 3 with the same text.
#define CHECK_REJECTED(BUNDLE, TEXT)                                              \
  do {                                                                            \
    const support::Bytes check_bundle = (BUNDLE);                                 \
    CHECK_THROWS(gsp::Reader(check_bundle.data(), check_bundle.size()), gsp::BadInput, TEXT); \
    const support::Result check_result = support::call("gsp.echo", check_bundle); \
    CHECK_EQ(check_result.status, 3);                                             \
    CHECK(check_result.text().find(TEXT) != std::string::npos);                   \
  } while (false)

TEST_CASE("validation.valid_bundle") {
  const Bytes bundle = valid_bundle();
  CHECK_EQ(bundle.size(), 128);
  CHECK_EQ(support::get_u32(bundle, entry_field(0, support::kNameOff)), 96);
  CHECK_EQ(support::get_u64(bundle, entry_field(0, support::kDataOff)), 104);
  CHECK_EQ(support::get_u32(bundle, entry_field(1, support::kNameOff)), 98);
  CHECK_EQ(support::get_u64(bundle, entry_field(1, support::kDataOff)), 120);
  CHECK(accepted(bundle));
  const gsp::Reader reader(bundle.data(), bundle.size());
  CHECK_EQ(reader.i32("ab", 2)(1, 0), 3);
  CHECK_EQ(reader.scalar<double>("c"), 2.5);
}

TEST_CASE("validation.truncated_header") {
  const Bytes bundle = valid_bundle();
  for (size_t length = 1; length < 16; ++length) {
    const Bytes truncated(bundle.begin(), bundle.begin() + static_cast<std::ptrdiff_t>(length));
    CHECK_REJECTED(truncated, "a bundle has 16 bytes or more");
  }
}

TEST_CASE("validation.bad_magic") {
  for (size_t i = 0; i < 4; ++i) {
    Bytes bundle = valid_bundle();
    bundle[i] ^= 0x20;
    CHECK_REJECTED(bundle, "magic bytes");
  }
  CHECK_REJECTED(Bytes(16, 0), "magic bytes");
}

TEST_CASE("validation.bad_version") {
  for (const uint32_t version : {0u, 2u, 0x01000000u, 0xFFFFFFFFu}) {
    Bytes bundle = valid_bundle();
    put_u32(bundle, 4, version);
    CHECK_REJECTED(bundle, "format version " + std::to_string(version));
  }
}

TEST_CASE("validation.count_too_large") {
  // The bundle has 128 bytes. 3 entries need 136 bytes for the header and the table.
  for (const uint32_t count : {3u, 4u, 1000u, 0x7FFFFFFFu, 0xFFFFFFFFu}) {
    Bytes bundle = valid_bundle();
    put_u32(bundle, 8, count);
    CHECK_REJECTED(bundle, "its " + std::to_string(count) + " entries need");
  }
  // A header with one entry and no entry table.
  Bytes header = valid_bundle();
  header.resize(16);
  put_u32(header, 8, 1);
  CHECK_REJECTED(header, "entries need 56");
  // 55 bytes are one byte too few for one entry.
  Bytes short_table = valid_bundle();
  short_table.resize(55);
  put_u32(short_table, 8, 1);
  CHECK_REJECTED(short_table, "entries need 56");
}

TEST_CASE("validation.name_outside_the_bundle") {
  // The name of entry 0 has 2 bytes. The bundle has 128 bytes.
  CHECK_REJECTED(with_u32(0, support::kNameOff, 127), "entry 0 has a name outside the bundle");
  CHECK_REJECTED(with_u32(0, support::kNameOff, 128), "entry 0 has a name outside the bundle");
  CHECK_REJECTED(with_u32(0, support::kNameOff, 0xFFFFFFFFu), "name outside the bundle");
  CHECK_REJECTED(with_u32(1, support::kNameOff, 128), "entry 1 has a name outside the bundle");
  CHECK_REJECTED(with_u32(1, support::kNameLen, 31), "entry 1 has a name outside the bundle");
  // A name that ends at the last byte is inside the bundle.
  CHECK(accepted(with_u32(0, support::kNameOff, 126)));
  CHECK(accepted(with_u32(1, support::kNameLen, 30)));
}

TEST_CASE("validation.empty_name") {
  CHECK_REJECTED(with_u32(0, support::kNameLen, 0), "entry 0 has an empty name");
  CHECK_REJECTED(with_u32(1, support::kNameLen, 0), "entry 1 has an empty name");
}

TEST_CASE("validation.name_too_long") {
  // This bundle has room for a name of 256 bytes after the entry table.
  gsp::Writer writer;
  const Bytes filler(400, 'x');
  writer.add_u8("data", filler.data(), 400, 1);
  const Bytes bundle = writer.to_bytes();
  const size_t name_off = support::get_u32(bundle, entry_field(0, support::kNameOff));
  CHECK(name_off + 256 <= bundle.size());

  Bytes too_long = bundle;
  put_u32(too_long, entry_field(0, support::kNameLen), 256);
  CHECK_REJECTED(too_long, "has a name of 256 bytes");
  Bytes much_too_long = bundle;
  put_u32(much_too_long, entry_field(0, support::kNameLen), 0xFFFFFFFFu);
  CHECK_REJECTED(much_too_long, "has a name of 4294967295 bytes");

  // 255 bytes is the maximum.
  Bytes longest = bundle;
  put_u32(longest, entry_field(0, support::kNameLen), 255);
  CHECK(accepted(longest));
  const gsp::Reader reader(longest.data(), longest.size());
  CHECK_EQ(reader.names()[0].size(), 255);
}

TEST_CASE("validation.duplicate_names") {
  // Entry 1 gets the name bytes of entry 0.
  Bytes bundle = valid_bundle();
  put_u32(bundle, entry_field(1, support::kNameOff), 96);
  put_u32(bundle, entry_field(1, support::kNameLen), 2);
  CHECK_REJECTED(bundle, "two entries have the name \"ab\"");

  // Two equal names with a different name between them, and at different offsets.
  gsp::Writer writer;
  writer.add_scalar("xy", 1.0);
  writer.add_scalar("m", 2.0);
  writer.add_scalar("xz", 3.0);
  Bytes three = writer.to_bytes();
  const size_t third_name = support::get_u32(three, entry_field(2, support::kNameOff));
  three[third_name + 1] = 'y';
  CHECK_REJECTED(three, "two entries have the name \"xy\"");
}

TEST_CASE("validation.unknown_dtype") {
  for (const uint32_t dtype : {0u, 6u, 7u, 0x100u, 0x80000001u, 0xFFFFFFFFu}) {
    CHECK_REJECTED(with_u32(0, support::kDType, dtype),
                   "entry 0 (\"ab\") has the unknown dtype " + std::to_string(dtype));
  }
  CHECK_REJECTED(with_u32(1, support::kDType, 0), "entry 1 (\"c\") has the unknown dtype 0");
}

TEST_CASE("validation.size_overflow") {
  // rows * cols overflows 64 bits.
  Bytes bundle = with_u64(0, support::kRows, uint64_t{1} << 32);
  put_u64(bundle, entry_field(0, support::kCols), uint64_t{1} << 32);
  CHECK_REJECTED(bundle, "which is too large");
  bundle = with_u64(0, support::kRows, kMaxU64);
  put_u64(bundle, entry_field(0, support::kCols), 2);
  CHECK_REJECTED(bundle, "which is too large");
  bundle = with_u64(0, support::kRows, 3);
  put_u64(bundle, entry_field(0, support::kCols), kMaxU64 / 2);
  CHECK_REJECTED(bundle, "which is too large");

  // rows * cols is in range, but the multiplication with the element size overflows.
  CHECK_REJECTED(with_u64(0, support::kRows, uint64_t{1} << 61), "which is too large");  // i32
  CHECK_REJECTED(with_u64(1, support::kRows, uint64_t{1} << 61), "which is too large");  // f64
  CHECK_REJECTED(with_u64(1, support::kCols, kMaxU64), "which is too large");

  // No overflow, but the data block is much longer than the bundle.
  CHECK_REJECTED(with_u64(1, support::kRows, (uint64_t{1} << 61) - 1), "data outside the bundle");
}

TEST_CASE("validation.unaligned_data_offset") {
  for (const uint64_t offset : {105u, 106u, 108u, 111u, 1u, 4u}) {
    CHECK_REJECTED(with_u64(0, support::kDataOff, offset), "which is not a multiple of 8");
  }
  CHECK_REJECTED(with_u64(1, support::kDataOff, 124), "entry 1 (\"c\") has the data offset 124");
  CHECK_REJECTED(with_u64(1, support::kDataOff, kMaxU64), "which is not a multiple of 8");

  // The rule also applies to an array with no elements.
  Bytes empty = with_u64(0, support::kRows, 0);
  put_u64(empty, entry_field(0, support::kDataOff), 100);
  CHECK_REJECTED(empty, "which is not a multiple of 8");
}

TEST_CASE("validation.data_outside_the_bundle") {
  // Entry 0 has 16 bytes of data at 104. The bundle has 128 bytes.
  CHECK_REJECTED(with_u64(0, support::kDataOff, 120), "entry 0 (\"ab\") has data outside");
  CHECK_REJECTED(with_u64(0, support::kDataOff, 128), "data outside the bundle");
  CHECK_REJECTED(with_u64(0, support::kDataOff, 136), "data outside the bundle");
  CHECK_REJECTED(with_u64(0, support::kDataOff, uint64_t{1} << 63), "data outside the bundle");
  // The sum of this offset and the data size overflows 64 bits.
  CHECK_REJECTED(with_u64(0, support::kDataOff, kMaxU64 - 7), "data outside the bundle");
  CHECK_REJECTED(with_u64(1, support::kDataOff, 128), "entry 1 (\"c\") has data outside");
  // More rows than the bundle has data for.
  CHECK_REJECTED(with_u64(0, support::kRows, 4), "data outside the bundle");
  CHECK_REJECTED(with_u64(1, support::kCols, 2), "data outside the bundle");
  // A truncated bundle loses the end of the last data block.
  Bytes truncated = valid_bundle();
  truncated.resize(127);
  CHECK_REJECTED(truncated, "entry 1 (\"c\") has data outside");

  // A block that ends at the last byte is inside the bundle.
  CHECK(accepted(with_u64(0, support::kDataOff, 112)));
  CHECK(accepted(with_u64(0, support::kRows, 3)));
}

TEST_CASE("validation.empty_array") {
  // An array with no elements can have each data offset that is a multiple of 8 and is
  // not larger than the bundle length.
  for (const uint64_t offset : {0u, 8u, 104u, 120u, 128u}) {
    Bytes bundle = with_u64(0, support::kRows, 0);
    put_u64(bundle, entry_field(0, support::kDataOff), offset);
    CHECK(accepted(bundle));
  }
  for (const uint64_t offset : {uint64_t{136}, uint64_t{1} << 40, kMaxU64 - 7}) {
    Bytes bundle = with_u64(0, support::kRows, 0);
    put_u64(bundle, entry_field(0, support::kDataOff), offset);
    CHECK_REJECTED(bundle, "data outside the bundle");
  }

  // One count is 0 and the other count is very large: the array has no elements.
  Bytes wide = with_u64(0, support::kRows, 0);
  put_u64(wide, entry_field(0, support::kCols), kMaxU64);
  CHECK(accepted(wide));
  Bytes tall = with_u64(0, support::kCols, 0);
  put_u64(tall, entry_field(0, support::kRows), kMaxU64);
  CHECK(accepted(tall));
  const gsp::Reader reader(tall.data(), tall.size());
  CHECK_EQ(reader.i32("ab").size(), 0);
  CHECK_EQ(reader.i32("ab").rows, kMaxU64);
  CHECK_THROWS(reader.i32("ab", 2), gsp::BadInput, "must have 2 columns");
}

TEST_CASE("validation.conditions_that_the_spec_does_not_reject") {
  // The validation list of SPEC section 3 does not name these conditions. The reader
  // accepts them.
  Bytes reserved = valid_bundle();
  put_u32(reserved, 12, 0xDEADBEEFu);
  put_u32(reserved, entry_field(0, support::kReserved), 7);
  CHECK(accepted(reserved));

  // A length that is not a multiple of 8.
  Bytes longer = valid_bundle();
  longer.push_back(0xAA);
  CHECK(accepted(longer));

  // Two entries that share one data block.
  Bytes shared = valid_bundle();
  put_u64(shared, entry_field(1, support::kDataOff), 104);
  CHECK(accepted(shared));
  const gsp::Reader reader(shared.data(), shared.size());
  CHECK(reader.f64("c").data == static_cast<const void*>(reader.i32("ab").data));
}
