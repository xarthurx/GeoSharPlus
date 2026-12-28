#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "gsp/gsp.h"

namespace {

void write_bytes(const std::filesystem::path& path,
                 const std::vector<uint8_t>& bytes) {
  std::ofstream file(path, std::ios::binary);
  if (!file) {
    throw std::runtime_error("cannot open " + path.string());
  }
  file.write(reinterpret_cast<const char*>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
  if (!file) {
    throw std::runtime_error("cannot write " + path.string());
  }
}

void replace_reserved_case_entry_name(std::vector<uint8_t>& bytes, size_t index,
                                      std::string_view name) {
  const size_t entry = 16 + index * 40;
  uint32_t offset = 0;
  uint32_t length = 0;
  std::memcpy(&offset, bytes.data() + entry, sizeof(offset));
  std::memcpy(&length, bytes.data() + entry + 4, sizeof(length));
  if (length != name.size()) {
    throw std::runtime_error("the case entry name has the wrong size");
  }
  std::memcpy(bytes.data() + offset, name.data(), name.size());
}

void write_case(const std::filesystem::path& folder,
                std::string_view function,
                const std::vector<int32_t>& input,
                const std::vector<int32_t>& output,
                std::string_view expected_error = {}) {
  std::filesystem::create_directories(folder);
  gsp::Writer writer;
  writer.add_str("x_fn", function);
  if (!input.empty()) {
    writer.add_i32("in/x", input.data(), input.size(), 1);
  }
  if (!expected_error.empty()) {
    writer.add_str("x_error", expected_error);
  } else if (output.size() == 1) {
    writer.add_scalar("out/y", output[0]);
  } else {
    writer.add_i32("out/y", output.data(), output.size(), 1);
  }
  std::vector<uint8_t> bytes = writer.to_bytes();
  replace_reserved_case_entry_name(bytes, 0, "__fn");
  if (!expected_error.empty()) {
    replace_reserved_case_entry_name(bytes, 2, "__error");
  }
  write_bytes(folder / "case.gspb", bytes);
}

void write_no_input_case(const std::filesystem::path& folder,
                         std::string_view function) {
  std::filesystem::create_directories(folder);
  gsp::Writer writer;
  writer.add_str("x_fn", function);
  writer.add_scalar("out/y", int32_t{0});
  std::vector<uint8_t> bytes = writer.to_bytes();
  replace_reserved_case_entry_name(bytes, 0, "__fn");
  write_bytes(folder / "case.gspb", bytes);
}

void write_cache_hit_case(const std::filesystem::path& folder) {
  std::filesystem::create_directories(folder);
  gsp::Writer writer;
  writer.add_str("x_fn", "sanitizer.cache_hit_oob");
  const std::int32_t key = 7;
  writer.add_i32("in/key", &key, 1, 1);
  writer.add_scalar("in/mode", std::int32_t{0});
  writer.add_scalar("out/y", std::int32_t{42});
  std::vector<uint8_t> bytes = writer.to_bytes();
  replace_reserved_case_entry_name(bytes, 0, "__fn");
  write_bytes(folder / "case.gspb", bytes);
}

}

int main(int argc, char** argv) {
  if (argc != 2) {
    return 2;
  }
  const std::filesystem::path root(argv[1]);
  std::filesystem::create_directories(root);
  write_case(root / "clean", "sanitizer.clean", {7, 8}, {7, 8});
  write_case(root / "recorded_oob", "sanitizer.recorded_oob", {7, 8}, {0});
  write_case(root / "changed_oob", "sanitizer.changed_oob", {0, 0}, {0});
  write_case(root / "signed_overflow", "sanitizer.signed_overflow", {0, 0}, {0});
  write_case(root / "status_mismatch", "sanitizer.clean", {7, 8}, {},
             "expected failure");
  write_no_input_case(root / "timeout", "sanitizer.never_returns");
  write_case(root / "timeout_recovery" / "01_timeout", "sanitizer.timeout_on_9",
             {9}, {0});
  write_case(root / "timeout_recovery" / "02_clean", "sanitizer.clean", {4}, {4});
  write_case(root / "recovery" / "01_first", "sanitizer.stop_on_7", {7}, {0});
  write_case(root / "recovery" / "02_between", "sanitizer.clean", {8}, {8});
  write_case(root / "recovery" / "03_second", "sanitizer.stop_on_9", {9}, {0});
  write_case(root / "recovery" / "04_after", "sanitizer.clean", {10}, {10});
  write_cache_hit_case(root / "cache_hit");
  write_case(root / "assertion", "sanitizer.assertion", {0}, {0});
  std::filesystem::create_directories(root / "empty");
  return 0;
}
