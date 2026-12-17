// Fuzz tests of the reader with a fixed seed. Each input must parse or give BadInput.
// A crash, a different exception or a report from a sanitizer is a failure.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <memory>
#include <vector>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

using support::Bytes;

namespace {

// The splitmix64 generator. The sequence is the same on each platform.
struct Random {
  uint64_t state;

  uint64_t next() {
    state += 0x9E3779B97F4A7C15u;
    uint64_t z = state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
  }
  // A value from 0 to n - 1.
  uint64_t below(uint64_t n) {
    return next() % n;
  }
  // One of the given values.
  uint64_t pick(std::initializer_list<uint64_t> values) {
    return values.begin()[below(values.size())];
  }
};

struct Counts {
  int accepted = 0;
  int rejected = 0;
};

// The sum of all bytes that the tests read through the reader. The tests print it, so
// the compiler cannot remove the reads.
uint64_t g_checksum = 0;

// Parses one input. If the reader accepts it, reads each name and each data byte.
// Returns true if the reader accepts the input. BadInput is the only permitted exception.
bool parse_and_read(const uint8_t* data, size_t size) {
  try {
    const gsp::Reader reader(data, size);
    for (const gsp::Reader::Entry& entry : reader.entries()) {
      for (const char c : entry.name) {
        g_checksum += static_cast<unsigned char>(c);
      }
      const auto* bytes = static_cast<const uint8_t*>(entry.data);
      const size_t count = entry.rows * entry.cols * support::element_size(entry.dtype);
      for (size_t i = 0; i < count; ++i) {
        g_checksum += bytes[i];
      }
      CHECK(reader.has(entry.name));
    }
    CHECK_EQ(reader.names().size(), reader.entries().size());
    return true;
  } catch (const gsp::BadInput&) {
    return false;
  }
}

// Gives one input to the reader and to gsp.echo, at an aligned address and at an
// address that is not aligned.
void exercise(const Bytes& input, Counts& counts) {
  // The copy has the exact size. AddressSanitizer reports a read after its end.
  const auto copy = support::heap_copy(input.data(), input.size());
  CHECK_EQ(reinterpret_cast<uintptr_t>(copy.get()) % 8, 0);
  const bool accepted = parse_and_read(copy.get(), input.size());
  (accepted ? counts.accepted : counts.rejected) += 1;

  // gsp.echo agrees with the reader. Its output has the same entries as the input.
  const support::Result echo = support::call("gsp.echo", copy.get(), input.size());
  CHECK_EQ(echo.status, accepted ? 0 : 3);
  if (accepted && echo.status == 0) {
    const gsp::Reader in(copy.get(), input.size());
    const gsp::Reader out(echo.bytes.data(), echo.bytes.size());
    CHECK(support::same_entries(in, out));
  }

  // The same bytes at an odd address give the same result.
  const std::unique_ptr<uint8_t[]> shifted(new uint8_t[input.size() + 1]);
  if (!input.empty()) {
    std::memcpy(shifted.get() + 1, input.data(), input.size());
  }
  CHECK_EQ(parse_and_read(shifted.get() + 1, input.size()), accepted);
}

// Valid bundles that the tests change.
std::vector<Bytes> seeds() {
  std::vector<Bytes> result;
  result.push_back(gsp::Writer().to_bytes());
  result.push_back(support::build(support::sample_specs()));

  gsp::Writer writer;
  const double v[6] = {0.5, 1.5, 2.5, 3.5, 4.5, 5.5};
  writer.add_f64("V", v, 2, 3);
  writer.add_scalar("count", int32_t{2});
  writer.add_scalar("flag", true);
  writer.add_str("label", "a mesh");
  writer.add_ragged_i32("groups", {{0, 1}, {}, {1}});
  writer.add_i64("none", nullptr, 0, 4);
  result.push_back(writer.to_bytes());
  return result;
}

void report(const char* test, const Counts& counts) {
  std::printf("  %s: %d accepted, %d rejected, checksum %llu\n", test, counts.accepted,
              counts.rejected, static_cast<unsigned long long>(g_checksum));
}

}  // namespace

TEST_CASE("fuzz.truncated_bundles") {
  Counts counts;
  for (const Bytes& seed : seeds()) {
    for (size_t length = 0; length < seed.size(); ++length) {
      Counts one;
      exercise(Bytes(seed.begin(), seed.begin() + static_cast<std::ptrdiff_t>(length)), one);
      // A length of 0 is an input with no bundle. A shorter header is never valid.
      CHECK(length != 0 || one.accepted == 1);
      CHECK(length == 0 || length >= 16 || one.rejected == 1);
      counts.accepted += one.accepted;
      counts.rejected += one.rejected;
    }
  }
  report("truncated", counts);
  CHECK(counts.rejected > 500);
}

TEST_CASE("fuzz.changed_bytes") {
  Random random{0x67737020667A7A31u};
  Counts counts;
  for (const Bytes& seed : seeds()) {
    const size_t table_end = 16 + 40 * static_cast<size_t>(support::get_u32(seed, 8));
    for (int variant = 0; variant < 3000; ++variant) {
      Bytes input = seed;
      const uint64_t changes = 1 + random.below(4);
      for (uint64_t change = 0; change < changes; ++change) {
        // Three of four changes are in the header and the entry table.
        const size_t range = random.below(4) != 0 ? table_end : input.size();
        const size_t position = static_cast<size_t>(random.below(range));
        switch (random.below(4)) {
          case 0:
            input[position] ^= static_cast<uint8_t>(1u << random.below(8));
            break;
          case 1:
            input[position] = static_cast<uint8_t>(random.next());
            break;
          case 2:
            input[position] = 0xFF;
            break;
          default:
            input[position] = 0x00;
            break;
        }
      }
      exercise(input, counts);
    }
  }
  report("changed bytes", counts);
  CHECK(counts.accepted > 100);
  CHECK(counts.rejected > 100);
}

TEST_CASE("fuzz.random_buffers") {
  Random random{0x67737020667A7A32u};
  Counts counts;
  for (int i = 0; i < 6000; ++i) {
    Bytes input(static_cast<size_t>(random.below(300)));
    for (uint8_t& byte : input) {
      byte = static_cast<uint8_t>(random.next());
    }
    // Each second buffer gets a valid header. The reader then reads the entry table.
    if (i % 2 == 0 && input.size() >= 16) {
      std::memcpy(input.data(), "GSPB", 4);
      support::put_u32(input, 4, 1);
      support::put_u32(input, 8, static_cast<uint32_t>(random.below(8)));
    }
    exercise(input, counts);
  }
  report("random buffers", counts);
  CHECK(counts.rejected > 5000);
}

TEST_CASE("fuzz.random_entry_tables") {
  // Each field of each entry gets a value from a list of critical values: values at the
  // limits of the validation rules, and values that make an addition or a
  // multiplication overflow.
  constexpr uint64_t kMax = std::numeric_limits<uint64_t>::max();
  Random random{0x67737020667A7A33u};
  Counts counts;
  for (int i = 0; i < 20000; ++i) {
    const size_t entry_count = static_cast<size_t>(random.below(4));
    const size_t table_end = 16 + 40 * entry_count;
    const uint64_t length = table_end + random.pick({0, 1, 7, 8, 16, 24, 64, 255, 256, 300});
    Bytes input(static_cast<size_t>(length));
    for (uint8_t& byte : input) {
      byte = static_cast<uint8_t>(random.next());
    }
    std::memcpy(input.data(), "GSPB", 4);
    support::put_u32(input, 4, 1);
    support::put_u32(input, 8, static_cast<uint32_t>(entry_count));
    for (size_t entry = 0; entry < entry_count; ++entry) {
      const uint64_t name_off =
          random.pick({16, table_end, table_end + entry, length - 1, length, length + 1, 0xFFFFFFFFu});
      const uint64_t name_len = random.pick({1, 1, 1, 2, 3, 0, 255, 256, 0xFFFFFFFFu});
      const uint64_t dtype = random.pick({1, 2, 3, 4, 5, 1, 2, 3, 4, 5, 0, 6, 0xFFFFFFFFu});
      const uint64_t rows = random.pick(
          {0, 1, 2, 3, 8, uint64_t{1} << 31, uint64_t{1} << 32, uint64_t{1} << 61, kMax / 8, kMax});
      const uint64_t cols = random.pick(
          {0, 1, 1, 2, 3, 4, uint64_t{1} << 32, uint64_t{1} << 61, uint64_t{1} << 63, kMax});
      const uint64_t data_off =
          random.pick({0, 8, 16, table_end, (table_end + 7) & ~uint64_t{7}, length & ~uint64_t{7},
                       length, length + 8, 4, 12, uint64_t{1} << 63, kMax - 7, kMax});
      support::put_u32(input, support::entry_field(entry, support::kNameOff),
                       static_cast<uint32_t>(name_off));
      support::put_u32(input, support::entry_field(entry, support::kNameLen),
                       static_cast<uint32_t>(name_len));
      support::put_u32(input, support::entry_field(entry, support::kDType),
                       static_cast<uint32_t>(dtype));
      support::put_u64(input, support::entry_field(entry, support::kRows), rows);
      support::put_u64(input, support::entry_field(entry, support::kCols), cols);
      support::put_u64(input, support::entry_field(entry, support::kDataOff), data_off);
    }
    exercise(input, counts);
  }
  report("random entry tables", counts);
  CHECK(counts.accepted > 500);
  CHECK(counts.rejected > 500);
}
