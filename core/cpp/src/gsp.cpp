// GeoSharPlus core: the bundle reader and writer, the function registry and the C ABI.
// core/SPEC.md is the contract for this file.
#include "gsp/gsp.h"

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <new>
#include <numeric>

// GspNative.cmake passes the content of core/VERSION.
#ifndef GSP_CORE_VERSION
  #define GSP_CORE_VERSION "unknown"
#endif

static_assert(std::endian::native == std::endian::little,
              "The bundle format is little-endian. The core reads and writes it directly.");
static_assert(sizeof(size_t) == 8, "The core needs a 64-bit platform.");

namespace gsp {
namespace {

constexpr uint64_t kHeaderSize = 16;
constexpr uint64_t kEntrySize = 40;
constexpr uint64_t kMaxNameLength = 255;
constexpr uint64_t kMaxU64 = std::numeric_limits<uint64_t>::max();
constexpr char kMagic[4] = {'G', 'S', 'P', 'B'};

// Returns the element size in bytes. Returns 0 if the dtype is not in the SPEC table.
uint64_t element_size(uint32_t dtype) {
  switch (static_cast<DType>(dtype)) {
    case DType::F64:
    case DType::I64:
      return 8;
    case DType::I32:
    case DType::F32:
      return 4;
    case DType::U8:
      return 1;
  }
  return 0;
}

const char* dtype_name(DType dtype) {
  switch (dtype) {
    case DType::F64:
      return "f64";
    case DType::I32:
      return "i32";
    case DType::U8:
      return "u8";
    case DType::I64:
      return "i64";
    case DType::F32:
      return "f32";
  }
  return "unknown";
}

template <class T>
T load(const uint8_t* p) {
  T value;
  std::memcpy(&value, p, sizeof(T));
  return value;
}

template <class T>
void store(uint8_t* p, T value) {
  std::memcpy(p, &value, sizeof(T));
}

uint64_t align8(uint64_t n) {
  return (n + 7) & ~uint64_t{7};
}

std::string quote(std::string_view text) {
  return '"' + std::string(text) + '"';
}

std::string shape(uint64_t rows, uint64_t cols) {
  return std::to_string(rows) + " x " + std::to_string(cols);
}

// Computes rows * cols * element size. Returns false if the result overflows 64 bits.
bool data_size(uint64_t rows, uint64_t cols, uint64_t element, uint64_t& bytes) {
  if (cols != 0 && rows > kMaxU64 / cols) {
    return false;
  }
  const uint64_t count = rows * cols;
  if (count > kMaxU64 / element) {
    return false;
  }
  bytes = count * element;
  return true;
}

// Throws BadInput for entry `index`. `name` is empty if the name is not known.
[[noreturn]] void bad_entry(uint64_t index, std::string_view name, const std::string& problem) {
  const std::string label = name.empty() ? "" : " (" + quote(name) + ")";
  throw BadInput("the input bundle is malformed: entry " + std::to_string(index) + label + " " +
                 problem);
}

// Lists the names of a bundle for an error message.
std::string list_names(const std::vector<Reader::Entry>& entries) {
  if (entries.empty()) {
    return "the input has no arrays";
  }
  const size_t shown = std::min<size_t>(entries.size(), 20);
  std::string text = "the input has ";
  for (size_t i = 0; i < shown; ++i) {
    text += (i == 0 ? "" : ", ") + quote(entries[i].name);
  }
  if (shown < entries.size()) {
    text += " and " + std::to_string(entries.size() - shown) + " more";
  }
  return text;
}

}  // namespace

Reader::Reader(const uint8_t* data, uint64_t len) {
  // A length of 0 means that there is no input bundle. The reader then has no entries.
  // It does not read the pointer, which can be NULL.
  if (len == 0) {
    return;
  }
  if (data == nullptr) {
    throw BadInput("the input pointer is NULL, but the input length is " + std::to_string(len));
  }
  if (len < kHeaderSize) {
    throw BadInput("the input bundle has " + std::to_string(len) +
                   " bytes, but a bundle has 16 bytes or more");
  }
  if (reinterpret_cast<uintptr_t>(data) % 8 != 0) {
    // The array views need 8-byte alignment. Copy the bundle to aligned storage.
    owned_.resize(len / 8 + 1);
    std::memcpy(owned_.data(), data, len);
    data = reinterpret_cast<const uint8_t*>(owned_.data());
  }
  if (std::memcmp(data, kMagic, sizeof(kMagic)) != 0) {
    throw BadInput("the input bundle does not start with the magic bytes \"GSPB\"");
  }
  const uint32_t version = load<uint32_t>(data + 4);
  if (version != kBundleFormat) {
    throw BadInput("the input bundle has the format version " + std::to_string(version) +
                   ", but this library reads version " + std::to_string(kBundleFormat));
  }
  const uint64_t count = load<uint32_t>(data + 8);
  const uint64_t table_end = kHeaderSize + kEntrySize * count;
  if (table_end > len) {
    throw BadInput("the input bundle has " + std::to_string(len) + " bytes, but its " +
                   std::to_string(count) + " entries need " + std::to_string(table_end));
  }

  entries_.reserve(count);
  for (uint64_t i = 0; i < count; ++i) {
    const uint8_t* entry = data + kHeaderSize + kEntrySize * i;
    const uint64_t name_off = load<uint32_t>(entry);
    const uint64_t name_len = load<uint32_t>(entry + 4);
    const uint32_t dtype = load<uint32_t>(entry + 8);
    const uint64_t rows = load<uint64_t>(entry + 16);
    const uint64_t cols = load<uint64_t>(entry + 24);
    const uint64_t data_off = load<uint64_t>(entry + 32);
    const uint64_t element = element_size(dtype);
    uint64_t bytes = 0;

    if (name_len == 0) {
      bad_entry(i, {}, "has an empty name");
    }
    if (name_len > kMaxNameLength) {
      bad_entry(i, {}, "has a name of " + std::to_string(name_len) + " bytes; the maximum is 255");
    }
    if (name_off > len || name_len > len - name_off) {
      bad_entry(i, {}, "has a name outside the bundle");
    }
    const std::string_view name(reinterpret_cast<const char*>(data) + name_off, name_len);
    if (element == 0) {
      bad_entry(i, name, "has the unknown dtype " + std::to_string(dtype));
    }
    if (!data_size(rows, cols, element, bytes)) {
      bad_entry(i, name, "has the shape " + shape(rows, cols) + ", which is too large");
    }
    if (data_off % 8 != 0) {
      bad_entry(i, name,
                "has the data offset " + std::to_string(data_off) +
                    ", which is not a multiple of 8");
    }
    if (data_off > len || bytes > len - data_off) {
      bad_entry(i, name, "has data outside the bundle");
    }
    entries_.push_back(Entry{name, static_cast<DType>(dtype), rows, cols, data + data_off});
  }

  // Sort the entry indices by name. Two equal names are then adjacent.
  by_name_.resize(entries_.size());
  std::iota(by_name_.begin(), by_name_.end(), uint32_t{0});
  std::sort(by_name_.begin(), by_name_.end(),
            [this](uint32_t a, uint32_t b) { return entries_[a].name < entries_[b].name; });
  for (size_t i = 1; i < by_name_.size(); ++i) {
    const std::string_view name = entries_[by_name_[i]].name;
    if (name == entries_[by_name_[i - 1]].name) {
      throw BadInput("the input bundle is malformed: two entries have the name " + quote(name));
    }
  }
}

const Reader::Entry* Reader::find(std::string_view name) const {
  const auto it = std::lower_bound(
      by_name_.begin(), by_name_.end(), name,
      [this](uint32_t index, std::string_view key) { return entries_[index].name < key; });
  if (it == by_name_.end() || entries_[*it].name != name) {
    return nullptr;
  }
  return &entries_[*it];
}

bool Reader::has(std::string_view name) const {
  return find(name) != nullptr;
}

std::vector<std::string> Reader::names() const {
  std::vector<std::string> result;
  result.reserve(entries_.size());
  for (const Entry& entry : entries_) {
    result.emplace_back(entry.name);
  }
  return result;
}

const Reader::Entry& Reader::require(std::string_view name, DType dtype, size_t cols) const {
  const Entry* entry = find(name);
  if (entry == nullptr) {
    throw BadInput("input " + quote(name) + " is missing (" + list_names(entries_) + ")");
  }
  if (entry->dtype != dtype) {
    throw BadInput("input " + quote(name) + " must have the type " + dtype_name(dtype) +
                   ", but it has the type " + dtype_name(entry->dtype));
  }
  if (cols != 0 && entry->cols != cols) {
    throw BadInput("input " + quote(name) + " must have " + std::to_string(cols) +
                   (cols == 1 ? " column" : " columns") + ", but its shape is " +
                   shape(entry->rows, entry->cols));
  }
  return *entry;
}

const void* Reader::scalar_data(std::string_view name, DType dtype) const {
  const Entry& entry = require(name, dtype, 0);
  if (entry.rows != 1 || entry.cols != 1) {
    throw BadInput("input " + quote(name) + " must be a scalar (a 1 x 1 array), but its shape is " +
                   shape(entry.rows, entry.cols));
  }
  return entry.data;
}

std::string Reader::str(std::string_view name) const {
  const Entry& entry = require(name, DType::U8, 0);
  if (entry.cols != 1) {
    throw BadInput("input " + quote(name) + " must be a string (an n x 1 array), but its shape is " +
                   shape(entry.rows, entry.cols));
  }
  return std::string(static_cast<const char*>(entry.data), entry.rows);
}

std::vector<std::vector<int32_t>> Reader::ragged_i32(std::string_view name) const {
  const std::string values_name = std::string(name) + ".values";
  const std::string offsets_name = std::string(name) + ".offsets";
  const ArrayView<int32_t> values = i32(values_name);
  const ArrayView<int32_t> offsets = i32(offsets_name);
  const std::string label = "input " + quote(offsets_name);
  const size_t count = offsets.size();
  if (count == 0) {
    throw BadInput(label + " must have one value or more");
  }
  if (offsets[0] != 0) {
    throw BadInput(label + " must start with 0, but it starts with " + std::to_string(offsets[0]));
  }
  for (size_t i = 1; i < count; ++i) {
    if (offsets[i] < offsets[i - 1]) {
      throw BadInput(label + " must not decrease, but value " + std::to_string(i) + " is " +
                     std::to_string(offsets[i]) + " and the value before it is " +
                     std::to_string(offsets[i - 1]));
    }
  }
  if (static_cast<uint64_t>(offsets[count - 1]) != values.size()) {
    throw BadInput(label + " must end with the value count of " + quote(values_name) + " (" +
                   std::to_string(values.size()) + "), but it ends with " +
                   std::to_string(offsets[count - 1]));
  }
  std::vector<std::vector<int32_t>> lists(count - 1);
  for (size_t i = 0; i + 1 < count; ++i) {
    lists[i].assign(values.data + offsets[i], values.data + offsets[i + 1]);
  }
  return lists;
}

void* Writer::alloc_raw(std::string_view name, DType dtype, size_t rows, size_t cols) {
  const uint64_t element = element_size(static_cast<uint32_t>(dtype));
  uint64_t bytes = 0;
  if (name.empty() || name.size() > kMaxNameLength) {
    throw Error("output " + quote(name) + " has a name of " + std::to_string(name.size()) +
                " bytes, but a name has 1 to 255 bytes");
  }
  if (element == 0) {
    throw Error("output " + quote(name) + " has an unknown dtype");
  }
  if (!data_size(rows, cols, element, bytes)) {
    throw Error("output " + quote(name) + " has the shape " + shape(rows, cols) +
                ", which is too large");
  }
  if (names_.find(name) != names_.end()) {
    throw Error("output " + quote(name) +
                " was added two times. This is a programming error in the function.");
  }
  // Whole 8-byte words give the alignment and the zero padding that the format needs.
  auto storage = std::make_unique<uint64_t[]>(bytes / 8 + (bytes % 8 != 0 ? 1 : 0));
  names_.emplace(name);
  entries_.push_back(Entry{std::string(name), dtype, rows, cols, bytes, std::move(storage)});
  return entries_.back().data.get();
}

void Writer::add_raw(std::string_view name,
                     DType dtype,
                     const void* data,
                     size_t rows,
                     size_t cols) {
  if (data == nullptr && rows != 0 && cols != 0) {
    throw Error("output " + quote(name) + " has a NULL data pointer, but its shape is " +
                shape(rows, cols));
  }
  void* storage = alloc_raw(name, dtype, rows, cols);
  const uint64_t bytes = entries_.back().bytes;
  if (bytes > 0) {
    std::memcpy(storage, data, bytes);
  }
}

void Writer::add_str(std::string_view name, std::string_view utf8) {
  add_raw(name, DType::U8, utf8.data(), utf8.size(), 1);
}

void Writer::add_ragged_i32(std::string_view name,
                            const std::vector<std::vector<int32_t>>& lists) {
  uint64_t total = 0;
  for (const std::vector<int32_t>& list : lists) {
    total += list.size();
  }
  // An offset is a 32-bit value.
  if (total > static_cast<uint64_t>(std::numeric_limits<int32_t>::max())) {
    throw Error("output " + quote(name) + " has " + std::to_string(total) +
                " values, but a list of integer lists has 2147483647 values or fewer");
  }
  int32_t* values = alloc_i32(std::string(name) + ".values", total, 1);
  int32_t* offsets = alloc_i32(std::string(name) + ".offsets", lists.size() + 1, 1);
  int32_t position = 0;
  for (const std::vector<int32_t>& list : lists) {
    *offsets++ = position;
    if (!list.empty()) {
      std::memcpy(values + position, list.data(), list.size() * sizeof(int32_t));
    }
    position += static_cast<int32_t>(list.size());
  }
  *offsets = position;
}

uint64_t Writer::byte_size() const {
  uint64_t size = kHeaderSize + kEntrySize * entries_.size();
  for (const Entry& entry : entries_) {
    size += entry.name.size();
  }
  // A name offset is a 32-bit value.
  if (size > std::numeric_limits<uint32_t>::max()) {
    throw Error("the output bundle has too many entries: " + std::to_string(entries_.size()));
  }
  size = align8(size);
  for (const Entry& entry : entries_) {
    size += align8(entry.bytes);
  }
  return size;
}

void Writer::write_to(uint8_t* dst) const noexcept {
  const uint64_t table_end = kHeaderSize + kEntrySize * entries_.size();
  uint64_t names_end = table_end;
  for (const Entry& entry : entries_) {
    names_end += entry.name.size();
  }

  std::memcpy(dst, kMagic, sizeof(kMagic));
  store<uint32_t>(dst + 4, kBundleFormat);
  store<uint32_t>(dst + 8, static_cast<uint32_t>(entries_.size()));
  store<uint32_t>(dst + 12, 0);

  uint8_t* slot = dst + kHeaderSize;
  uint64_t name_off = table_end;
  uint64_t data_off = align8(names_end);
  std::memset(dst + names_end, 0, data_off - names_end);
  for (const Entry& entry : entries_) {
    store<uint32_t>(slot, static_cast<uint32_t>(name_off));
    store<uint32_t>(slot + 4, static_cast<uint32_t>(entry.name.size()));
    store<uint32_t>(slot + 8, static_cast<uint32_t>(entry.dtype));
    store<uint32_t>(slot + 12, 0);
    store<uint64_t>(slot + 16, entry.rows);
    store<uint64_t>(slot + 24, entry.cols);
    store<uint64_t>(slot + 32, data_off);
    std::memcpy(dst + name_off, entry.name.data(), entry.name.size());
    if (entry.bytes > 0) {
      std::memcpy(dst + data_off, entry.data.get(), entry.bytes);
    }
    // Fill the gap after the data block with zeros.
    const uint64_t block = align8(entry.bytes);
    std::memset(dst + data_off + entry.bytes, 0, block - entry.bytes);
    slot += kEntrySize;
    name_off += entry.name.size();
    data_off += block;
  }
}

std::vector<uint8_t> Writer::to_bytes() const {
  std::vector<uint8_t> bytes(byte_size());
  write_to(bytes.data());
  return bytes;
}

namespace {

// Returns true if the name matches [a-z0-9_]+(\.[a-z0-9_]+)+.
bool is_function_name(std::string_view name) {
  size_t dots = 0;
  size_t length = 0;  // the length of the current part
  for (const char c : name) {
    if (c == '.') {
      if (length == 0) {
        return false;
      }
      ++dots;
      length = 0;
    } else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') {
      ++length;
    } else {
      return false;
    }
  }
  return length > 0 && dots > 0;
}

void builtin_list(const Reader& in, Writer& out);
void builtin_info(const Reader& in, Writer& out);
void builtin_echo(const Reader& in, Writer& out);

// The function registry. The registrars write it while the library loads. After that it
// is read-only, so gsp_call needs no lock.
struct Registry {
  std::map<std::string, Function, std::less<>> functions;
  std::vector<std::string> faults;

  Registry() {
    functions.emplace("gsp.echo", &builtin_echo);
    functions.emplace("gsp.info", &builtin_info);
    functions.emplace("gsp.list", &builtin_list);
  }

  void add(const char* name, Function fn) {
    if (name == nullptr || fn == nullptr) {
      faults.emplace_back("a registration has a NULL name or a NULL function");
    } else if (!is_function_name(name)) {
      faults.push_back("the function name " + quote(name) + " is not valid");
    } else if (std::string_view(name).starts_with("gsp.")) {
      faults.push_back("the function name " + quote(name) + " uses the reserved prefix \"gsp.\"");
    } else if (!functions.emplace(name, fn).second) {
      faults.push_back("the function name " + quote(name) + " is registered two times");
    }
  }
};

// A function-local static has no initialization order problem.
Registry& registry() {
  static Registry instance;
  return instance;
}

// True if a registration ran out of memory. Only the registrars write it.
bool& registration_failed() {
  static bool failed = false;
  return failed;
}

// gsp.list: all function names, sorted, joined with '\n'.
void builtin_list(const Reader&, Writer& out) {
  std::string names;
  for (const auto& function : registry().functions) {
    names += (names.empty() ? "" : "\n") + function.first;
  }
  out.add_str("names", names);
}

// gsp.info: the versions of this library.
void builtin_info(const Reader&, Writer& out) {
  out.add_str("core_version", GSP_CORE_VERSION);
  out.add_scalar("abi", kAbiVersion);
  out.add_scalar("bundle_format", static_cast<int32_t>(kBundleFormat));
}

// gsp.echo: the input bundle, entry for entry.
void builtin_echo(const Reader& in, Writer& out) {
  for (const Reader::Entry& entry : in.entries()) {
    out.add_raw(entry.name, entry.dtype, entry.data, entry.rows, entry.cols);
  }
}

// Returns the length of the valid UTF-8 sequence at the start of text. Returns 0 if the
// first byte does not start a valid sequence.
size_t utf8_sequence(std::string_view text) {
  const auto byte = [text](size_t i) { return static_cast<unsigned char>(text[i]); };
  const auto tail = [text, byte](size_t i) { return i < text.size() && (byte(i) & 0xC0) == 0x80; };
  const unsigned char first = byte(0);
  if (first < 0x80) {
    return 1;
  }
  if (first >= 0xC2 && first <= 0xDF) {
    return tail(1) ? 2 : 0;
  }
  if (first >= 0xE0 && first <= 0xEF && tail(1) && tail(2)) {
    const bool overlong = first == 0xE0 && byte(1) < 0xA0;
    const bool surrogate = first == 0xED && byte(1) > 0x9F;
    return overlong || surrogate ? 0 : 3;
  }
  if (first >= 0xF0 && first <= 0xF4 && tail(1) && tail(2) && tail(3)) {
    const bool overlong = first == 0xF0 && byte(1) < 0x90;
    const bool too_large = first == 0xF4 && byte(1) > 0x8F;
    return overlong || too_large ? 0 : 4;
  }
  return 0;
}

// Puts the message in a malloc buffer for the caller and returns the status. A message
// can contain bytes from an input name. '?' replaces each byte that is not valid UTF-8.
int32_t fail(Status status, std::string message, uint8_t** out, uint64_t* out_len) {
  for (size_t i = 0; i < message.size();) {
    const size_t length = utf8_sequence(std::string_view(message).substr(i));
    if (length == 0) {
      message[i] = '?';
    }
    i += std::max<size_t>(length, 1);
  }
  auto* buffer = static_cast<uint8_t*>(std::malloc(std::max<size_t>(message.size(), 1)));
  if (buffer != nullptr) {
    std::memcpy(buffer, message.data(), message.size());
    *out = buffer;
    *out_len = message.size();
  }
  return static_cast<int32_t>(status);
}

// Runs one call. out and out_len are not NULL. An exception leaves this function only if
// the library cannot build an error message.
int32_t dispatch(const char* name,
                 const uint8_t* in,
                 uint64_t in_len,
                 uint8_t** out,
                 uint64_t* out_len) {
  if (name == nullptr) {
    return fail(Status::InternalError, "gsp_call: the function name is NULL", out, out_len);
  }
  const Registry& known = registry();
  if (registration_failed() || !known.faults.empty()) {
    std::string message = "the native library has a registration fault:";
    if (registration_failed()) {
      message += " a registration ran out of memory;";
    }
    for (const std::string& fault : known.faults) {
      message += " " + fault + ";";
    }
    message.pop_back();
    return fail(Status::InternalError, message, out, out_len);
  }
  const auto found = known.functions.find(std::string_view(name));
  if (found == known.functions.end()) {
    return fail(Status::UnknownFunction,
                "unknown function " + quote(name) + ". Call \"gsp.list\" for the function names.",
                out, out_len);
  }

  Status status = Status::InternalError;
  std::string message;
  try {
    const Reader reader(in, in_len);
    Writer writer;
    found->second(reader, writer);
    const uint64_t size = writer.byte_size();
    auto* buffer = static_cast<uint8_t*>(std::malloc(size));
    if (buffer == nullptr) {
      throw std::bad_alloc();
    }
    writer.write_to(buffer);
    *out = buffer;
    *out_len = size;
    return static_cast<int32_t>(Status::Ok);
  } catch (const BadInput& error) {
    status = Status::BadInput;
    message = error.what();
  } catch (const Error& error) {
    status = Status::FunctionError;
    message = error.what();
  } catch (const std::bad_alloc&) {
    message = "out of memory";
  } catch (const std::exception& error) {
    message = std::string("internal error: ") + error.what();
  } catch (...) {
    message = "internal error: an unknown exception";
  }
  // The message starts with the function name.
  return fail(status, std::string(name) + ": " + message, out, out_len);
}

}  // namespace

Registrar::Registrar(const char* name, Function fn) noexcept {
  // An exception here would stop the host process while the library loads.
  try {
    registry().add(name, fn);
  } catch (...) {
    registration_failed() = true;
  }
}

}  // namespace gsp

extern "C" {

int32_t gsp_abi_version(void) noexcept {
  return gsp::kAbiVersion;
}

int32_t gsp_call(const char* name,
                 const uint8_t* in,
                 uint64_t in_len,
                 uint8_t** out,
                 uint64_t* out_len) noexcept {
  if (out != nullptr) {
    *out = nullptr;
  }
  if (out_len != nullptr) {
    *out_len = 0;
  }
  // Without the two output pointers the call cannot return a bundle or a message.
  if (out == nullptr || out_len == nullptr) {
    return static_cast<int32_t>(gsp::Status::InternalError);
  }
  try {
    return gsp::dispatch(name, in, in_len, out, out_len);
  } catch (...) {
    // The library could not allocate the error message. *out stays NULL and *out_len
    // stays 0, as SPEC section 2 specifies.
    return static_cast<int32_t>(gsp::Status::InternalError);
  }
}

void gsp_free(uint8_t* buffer) noexcept {
  std::free(buffer);
}

}  // extern "C"
