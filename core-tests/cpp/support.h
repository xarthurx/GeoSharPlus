// Helpers that the core tests share: raw bundle bytes, sample bundles and gsp_call.
#pragma once

#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "gsp/gsp.h"

namespace support {

using Bytes = std::vector<uint8_t>;

// The offsets of the fields in one entry of the entry table. See SPEC section 3.
enum Field : size_t {
  kNameOff = 0,
  kNameLen = 4,
  kDType = 8,
  kReserved = 12,
  kRows = 16,
  kCols = 24,
  kDataOff = 32
};

// The offset of a field of entry `index` in a bundle.
inline size_t entry_field(size_t index, Field field) {
  return 16 + 40 * index + static_cast<size_t>(field);
}

inline uint32_t get_u32(const Bytes& bytes, size_t offset) {
  uint32_t value = 0;
  std::memcpy(&value, bytes.data() + offset, sizeof(value));
  return value;
}

inline uint64_t get_u64(const Bytes& bytes, size_t offset) {
  uint64_t value = 0;
  std::memcpy(&value, bytes.data() + offset, sizeof(value));
  return value;
}

inline void put_u32(Bytes& bytes, size_t offset, uint32_t value) {
  std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

inline void put_u64(Bytes& bytes, size_t offset, uint64_t value) {
  std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

inline size_t align8(size_t n) {
  return (n + 7) & ~size_t{7};
}

inline size_t element_size(gsp::DType dtype) {
  switch (dtype) {
    case gsp::DType::F64:
    case gsp::DType::I64:
      return 8;
    case gsp::DType::I32:
    case gsp::DType::F32:
      return 4;
    case gsp::DType::U8:
      return 1;
  }
  return 0;
}

// The result of one gsp_call. It owns a copy of the output buffer.
struct Result {
  int32_t status = -1;
  Bytes bytes;

  std::string text() const {
    return std::string(bytes.begin(), bytes.end());
  }
};

// Calls gsp_call, copies the output and gives the buffer to gsp_free.
inline Result call(const char* name, const uint8_t* in, uint64_t in_len) {
  uint8_t* out = nullptr;
  uint64_t out_len = 0;
  Result result;
  result.status = gsp_call(name, in, in_len, &out, &out_len);
  if (out != nullptr) {
    result.bytes.assign(out, out + out_len);
  }
  gsp_free(out);
  return result;
}

inline Result call(const char* name, const Bytes& in) {
  return call(name, in.data(), in.size());
}

inline Result call(const char* name) {
  return call(name, nullptr, 0);
}

// Returns true if two bundles have the same entries in the same order: the names, the
// types, the shapes and the data bytes.
inline bool same_entries(const gsp::Reader& a, const gsp::Reader& b) {
  if (a.entries().size() != b.entries().size()) {
    return false;
  }
  for (size_t i = 0; i < a.entries().size(); ++i) {
    const gsp::Reader::Entry& x = a.entries()[i];
    const gsp::Reader::Entry& y = b.entries()[i];
    if (x.name != y.name || x.dtype != y.dtype || x.rows != y.rows || x.cols != y.cols) {
      return false;
    }
    const size_t size = x.rows * x.cols * element_size(x.dtype);
    if (size > 0 && std::memcmp(x.data, y.data, size) != 0) {
      return false;
    }
  }
  return true;
}

// The name, the type and the shape of one array of a sample bundle.
struct Spec {
  std::string name;
  gsp::DType dtype;
  size_t rows;
  size_t cols;
};

// The data bytes of entry `index` of a sample bundle.
inline Bytes pattern(size_t index, size_t size) {
  Bytes bytes(size);
  for (size_t i = 0; i < size; ++i) {
    bytes[i] = static_cast<uint8_t>(index * 31 + i * 7 + 1);
  }
  return bytes;
}

// Adds one array for each spec to the writer. Entry i has the data pattern(i, size).
inline void fill(gsp::Writer& writer, const std::vector<Spec>& specs) {
  for (size_t i = 0; i < specs.size(); ++i) {
    const Spec& spec = specs[i];
    const Bytes data = pattern(i, spec.rows * spec.cols * element_size(spec.dtype));
    writer.add_raw(spec.name, spec.dtype, data.data(), spec.rows, spec.cols);
  }
}

// Builds a bundle from specs with the writer.
inline Bytes build(const std::vector<Spec>& specs) {
  gsp::Writer writer;
  fill(writer, specs);
  return writer.to_bytes();
}

// A bundle with each dtype, empty arrays, a scalar and names of different lengths.
inline std::vector<Spec> sample_specs() {
  using gsp::DType;
  return {
      {"V", DType::F64, 4, 3},
      {"F", DType::I32, 2, 3},
      {"label", DType::U8, 5, 1},
      {"ids", DType::I64, 3, 1},
      {"weights", DType::F32, 1, 5},
      {"empty_rows", DType::F64, 0, 3},
      {"x", DType::U8, 1, 1},
      {"empty_cols", DType::I32, 2, 0},
      {"a_long_name_with_many_characters.values", DType::I32, 7, 1},
      {"last_is_empty", DType::F32, 0, 0},
  };
}

// Copies bytes to a heap block of the exact size. AddressSanitizer then reports each
// read after the end of the bundle.
inline std::unique_ptr<uint8_t[]> heap_copy(const uint8_t* data, size_t size) {
  std::unique_ptr<uint8_t[]> copy(new uint8_t[size]);
  if (size > 0) {
    std::memcpy(copy.get(), data, size);
  }
  return copy;
}

}  // namespace support
