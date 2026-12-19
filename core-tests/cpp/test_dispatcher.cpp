// Tests of gsp_call: each status code, the messages, NULL arguments and the built-in
// functions. test_functions.cpp has the functions with the prefix "test.".
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

using support::Bytes;

namespace {

// The input of test.scale: x is rows x 3 with the values 1, 2, 3, ...
Bytes scale_input(size_t rows, double factor) {
  std::vector<double> x(rows * 3);
  for (size_t i = 0; i < x.size(); ++i) {
    x[i] = static_cast<double>(i + 1);
  }
  gsp::Writer writer;
  writer.add_f64("x", x.data(), rows, 3);
  writer.add_scalar("factor", factor);
  return writer.to_bytes();
}

Bytes warning_count_input(int32_t count) {
  gsp::Writer writer;
  writer.add_scalar("count", count);
  return writer.to_bytes();
}

Bytes reserved_name_input(std::string_view name) {
  gsp::Writer writer;
  writer.add_str(std::string(name.size(), 'x'), "payload");
  Bytes bytes = writer.to_bytes();
  const size_t name_offset = support::get_u32(bytes, support::entry_field(0, support::kNameOff));
  std::memcpy(bytes.data() + name_offset, name.data(), name.size());
  return bytes;
}

std::vector<std::string> split_lines(const std::string& text) {
  std::vector<std::string> lines;
  size_t begin = 0;
  for (size_t end = text.find('\n'); end != std::string::npos; end = text.find('\n', begin)) {
    lines.push_back(text.substr(begin, end - begin));
    begin = end + 1;
  }
  lines.push_back(text.substr(begin));
  return lines;
}

}  // namespace

TEST_CASE("dispatcher.abi_version") {
  CHECK_EQ(gsp_abi_version(), 2);
  CHECK_EQ(gsp::kAbiVersion, 2);
  CHECK_EQ(gsp::kBundleFormat, 1);
}

TEST_CASE("dispatcher.status_ok") {
  const support::Result result = support::call("test.scale", scale_input(2, 0.5));
  CHECK_EQ(result.status, 0);
  const gsp::Reader reader(result.bytes.data(), result.bytes.size());
  CHECK(reader.names() == (std::vector<std::string>{"scaled", "sum", "count", "note"}));
  const auto scaled = reader.f64("scaled", 3);
  CHECK_EQ(scaled.rows, 2);
  CHECK_EQ(scaled(0, 0), 0.5);
  CHECK_EQ(scaled(1, 2), 3.0);
  CHECK_EQ(reader.scalar<double>("sum"), 10.5);
  CHECK_EQ(reader.scalar<int64_t>("count"), 6);
  CHECK_EQ(reader.str("note"), "scaled 2 rows");

  // A function that reads nothing works with no input bundle and with an empty bundle.
  const support::Result no_input = support::call("test.no_input");
  CHECK_EQ(no_input.status, 0);
  const gsp::Reader answer(no_input.bytes.data(), no_input.bytes.size());
  CHECK_EQ(answer.scalar<int32_t>("answer"), 42);
  CHECK_EQ(support::call("test.no_input", gsp::Writer().to_bytes()).status, 0);
  const uint8_t byte = 0;
  CHECK_EQ(support::call("test.no_input", &byte, 0).status, 0);
}

TEST_CASE("dispatcher.warnings_are_reserved_output_and_keep_status_ok") {
  const support::Result warned = support::call("test.warn");
  CHECK_EQ(warned.status, 0);
  const gsp::Reader reader(warned.bytes.data(), warned.bytes.size());
  CHECK(reader.names() == (std::vector<std::string>{
      "answer", "__warnings"}));
  CHECK_EQ(reader.scalar<int32_t>("answer"), 42);
  CHECK_EQ(reader.str("__warnings"),
           "1 vertex has no incident face; its adjacency list is empty.\n"
           "the result is still defined");

  const support::Result clean = support::call("test.no_input");
  CHECK_EQ(clean.status, 0);
  const gsp::Reader clean_reader(clean.bytes.data(), clean.bytes.size());
  CHECK(!clean_reader.has("__warnings"));

  const support::Result max_count = support::call("test.warn_maximum");
  CHECK_EQ(max_count.status, 0);
  const gsp::Reader max_count_reader(max_count.bytes.data(), max_count.bytes.size());
  const std::string maximum_warnings = max_count_reader.str("__warnings");
  CHECK_EQ(maximum_warnings.size(), 16 * 1024 + 15);
  CHECK_EQ(std::count(maximum_warnings.begin(), maximum_warnings.end(), '\n'), 15);

  const support::Result empty = support::call("test.warn_empty");
  CHECK_EQ(empty.status, 0);
  if (empty.status != 0) {
    return;
  }
  const gsp::Reader empty_reader(empty.bytes.data(), empty.bytes.size());
  CHECK_EQ(empty_reader.scalar<int32_t>("answer"), 1);
  CHECK(!empty_reader.has("__warnings"));

  const support::Result controls = support::call("test.warn_nul");
  CHECK_EQ(controls.status, 0);
  const gsp::Reader controls_reader(controls.bytes.data(), controls.bytes.size());
  CHECK_EQ(controls_reader.str("__warnings"), "n u l x");

  const support::Result newline = support::call("test.warn_newline");
  CHECK_EQ(newline.status, 0);
  const gsp::Reader newline_reader(newline.bytes.data(), newline.bytes.size());
  CHECK_EQ(newline_reader.str("__warnings"), "two lines");

  const support::Result invalid_utf8 = support::call("test.warn_bad_utf8");
  CHECK_EQ(invalid_utf8.status, 0);
  const gsp::Reader invalid_reader(invalid_utf8.bytes.data(), invalid_utf8.bytes.size());
  const std::string replacement = "\xEF\xBF\xBD";
  std::string expected_invalid = "bad" + replacement + "after/";
  for (int i = 0; i < 3; ++i) {
    expected_invalid += replacement;
  }
  expected_invalid += "/";
  for (int i = 0; i < 3; ++i) {
    expected_invalid += replacement;
  }
  expected_invalid += "/";
  for (int i = 0; i < 4; ++i) {
    expected_invalid += replacement;
  }
  expected_invalid += "valid/\xC3\xA9/\xE2\x82\xAC/\xF0\x9F\x8C\x8D";
  CHECK_EQ(invalid_reader.str("__warnings"), expected_invalid);

  const support::Result truncated_utf8 = support::call("test.warn_truncated_utf8");
  CHECK_EQ(truncated_utf8.status, 0);
  const gsp::Reader truncated_reader(truncated_utf8.bytes.data(), truncated_utf8.bytes.size());
  CHECK_EQ(truncated_reader.str("__warnings"), "pre\xEF\xBF\xBDx");

  const support::Result long_warning = support::call("test.warn_long");
  CHECK_EQ(long_warning.status, 0);
  const gsp::Reader long_reader(long_warning.bytes.data(), long_warning.bytes.size());
  const std::string long_text = long_reader.str("__warnings");
  CHECK_EQ(long_text.size(), size_t{1024});
  CHECK_EQ(long_text, std::string(1021, 'x') + "...");

  const support::Result multi_byte_cut = support::call("test.warn_multibyte_cut");
  CHECK_EQ(multi_byte_cut.status, 0);
  const gsp::Reader multi_byte_reader(multi_byte_cut.bytes.data(), multi_byte_cut.bytes.size());
  const std::string multi_byte_text = multi_byte_reader.str("__warnings");
  CHECK_EQ(multi_byte_text, std::string(1020, 'x') + "...");
  CHECK_EQ(multi_byte_text.size(), size_t{1023});

  const support::Result expanded = support::call("test.warn_replacement_expands");
  CHECK_EQ(expanded.status, 0);
  const gsp::Reader expanded_reader(expanded.bytes.data(), expanded.bytes.size());
  const std::string expanded_text = expanded_reader.str("__warnings");
  std::string expected_expanded;
  for (int i = 0; i < 340; ++i) {
    expected_expanded += replacement;
  }
  expected_expanded += "...";
  CHECK_EQ(expanded_text, expected_expanded);
  CHECK_EQ(expanded_text.size(), size_t{1023});
}

TEST_CASE("dispatcher.warning_overflow_preserves_results_and_is_deterministic") {
  const auto call_many = [](int32_t count) {
    return support::call("test.warn_many", warning_count_input(count));
  };
  const auto warning_lines = [](const support::Result& result) {
    CHECK_EQ(result.status, 0);
    const gsp::Reader reader(result.bytes.data(), result.bytes.size());
    CHECK_EQ(reader.scalar<int32_t>("answer"), 1);
    CHECK(reader.has("__warnings"));
    return split_lines(reader.str("__warnings"));
  };

  const std::vector<std::string> fifteen = warning_lines(call_many(15));
  CHECK_EQ(fifteen.size(), size_t{15});
  CHECK_EQ(fifteen[0], "warning 0");
  CHECK_EQ(fifteen[14], "warning 14");

  const std::vector<std::string> sixteen = warning_lines(call_many(16));
  CHECK_EQ(sixteen.size(), size_t{16});
  CHECK_EQ(sixteen[15], "warning 15");

  const std::vector<std::string> seventeen = warning_lines(call_many(17));
  CHECK_EQ(seventeen.size(), size_t{16});
  CHECK_EQ(seventeen[14], "warning 14");
  CHECK_EQ(seventeen[15], "2 more warnings are not shown.");

  const support::Result many = call_many(100);
  const std::vector<std::string> many_lines = warning_lines(many);
  CHECK_EQ(many_lines.size(), size_t{16});
  CHECK_EQ(many_lines[15], "85 more warnings are not shown.");
  const support::Result repeated = call_many(100);
  CHECK(support::same_entries(gsp::Reader(many.bytes.data(), many.bytes.size()),
                              gsp::Reader(repeated.bytes.data(), repeated.bytes.size())));
}

TEST_CASE("dispatcher.reserved_output_remains_an_internal_error") {
  const support::Result reserved = support::call("test.reserved_output");
  CHECK_EQ(reserved.status, 4);
  CHECK(reserved.text().find("reserved name") != std::string::npos);

  gsp::Writer writer;
  CHECK_THROWS(writer.add_scalar("__reserved", int32_t{1}), gsp::WriterError,
               "reserved name");
}

TEST_CASE("dispatcher.function_error_is_status_1") {
  const support::Result result = support::call("test.throw_error");
  CHECK_EQ(result.status, 1);
  CHECK_EQ(result.text(), "test.throw_error: the value 7 is not valid");

  gsp::Writer writer;
  writer.add_scalar("value", int32_t{-3});
  const support::Result with_value = support::call("test.throw_error", writer.to_bytes());
  CHECK_EQ(with_value.status, 1);
  CHECK_EQ(with_value.text(), "test.throw_error: the value -3 is not valid");

  // A second array with the same name is a programming error in the function.
  const support::Result twice = support::call("test.add_twice");
  CHECK_EQ(twice.status, 4);
  CHECK_EQ(twice.text(), "test.add_twice: the function broke its signature: "
                         "output \"a\" was added two times. "
                         "This is a programming error in the function.");
}

TEST_CASE("dispatcher.bad_input_is_status_3") {
  // The function reads an array that the input does not have.
  const support::Result missing = support::call("test.scale");
  CHECK_EQ(missing.status, 3);
  CHECK_EQ(missing.text(), "test.scale: input \"x\" is missing (the input has no arrays)");

  // The array has a wrong type.
  gsp::Writer writer;
  writer.add_scalar("x", int32_t{1});
  const support::Result wrong_type = support::call("test.scale", writer.to_bytes());
  CHECK_EQ(wrong_type.status, 3);
  CHECK_EQ(wrong_type.text(),
           "test.scale: input \"x\" must have the type f64, but it has the type i32");

  // The function throws gsp::BadInput.
  const support::Result thrown = support::call("test.throw_bad_input");
  CHECK_EQ(thrown.status, 4);
  CHECK_EQ(thrown.text(), "test.throw_bad_input: the function and its signature disagree: "
                          "the test function rejects the input");

  // The bundle is malformed. The function does not run.
  Bytes bundle = scale_input(1, 1.0);
  bundle[0] = 'X';
  const support::Result malformed = support::call("test.throw_error", bundle);
  CHECK_EQ(malformed.status, 3);
  CHECK_EQ(malformed.text(),
           "test.throw_error: the input bundle does not start with the magic bytes \"GSPB\"");

  // A NULL input with a length is an error.
  const support::Result null_input = support::call("test.no_input", nullptr, 16);
  CHECK_EQ(null_input.status, 3);
  CHECK(null_input.text().find("the input pointer is NULL") != std::string::npos);
}

TEST_CASE("dispatcher.unknown_function_is_status_2") {
  const support::Result result = support::call("test.does_not_exist", scale_input(1, 1.0));
  CHECK_EQ(result.status, 2);
  CHECK_EQ(result.text(),
           "unknown function \"test.does_not_exist\". Call \"gsp.list\" for the function names.");
  CHECK_EQ(support::call("").status, 2);
  CHECK_EQ(support::call("gsp").status, 2);
  CHECK_EQ(support::call("gsp.List").status, 2);
  CHECK_EQ(support::call("test.scale ").status, 2);
  // The name is checked before the input.
  CHECK_EQ(support::call("nope.nope", nullptr, 16).status, 2);
}

TEST_CASE("dispatcher.other_exceptions_are_status_4") {
  const support::Result runtime_error = support::call("test.throw_runtime_error");
  CHECK_EQ(runtime_error.status, 4);
  CHECK_EQ(runtime_error.text(), "test.throw_runtime_error: internal error: boom");

  const support::Result integer = support::call("test.throw_int");
  CHECK_EQ(integer.status, 4);
  CHECK_EQ(integer.text(), "test.throw_int: internal error: an unknown exception");

  const support::Result bad_alloc = support::call("test.throw_bad_alloc");
  CHECK_EQ(bad_alloc.status, 4);
  CHECK_EQ(bad_alloc.text(), "test.throw_bad_alloc: out of memory");
}

TEST_CASE("dispatcher.message_is_valid_utf8") {
  // The function throws a message with the byte FF. '?' replaces the byte. The valid
  // two-byte sequence C3 A9 stays.
  const support::Result result = support::call("test.throw_bad_utf8");
  CHECK_EQ(result.status, 1);
  CHECK_EQ(result.text(), "test.throw_bad_utf8: caf\xC3\xA9 ? end");

  // A function name with bytes that are not UTF-8.
  const support::Result unknown = support::call("bad\xC0\x80name\xE2\x82");
  CHECK_EQ(unknown.status, 2);
  CHECK(unknown.text().starts_with("unknown function \"bad??name??\""));

  // An array name with bytes that are not UTF-8 is in the list of the available names.
  gsp::Writer writer;
  writer.add_scalar("ok\xF0\x9F\x8C\x8D", 1.0);
  writer.add_scalar("bad\xFF\xFE", 2.0);
  writer.add_scalar("cut\xF0\x9F", 3.0);
  const support::Result missing = support::call("test.scale", writer.to_bytes());
  CHECK_EQ(missing.status, 3);
  CHECK_EQ(missing.text(), "test.scale: input \"ok\xF0\x9F\x8C\x8D\" is not an input of this function "
                           "(its inputs are \"x\", \"factor\")");
}

TEST_CASE("dispatcher.null_arguments") {
  const Bytes input = scale_input(1, 1.0);
  uint8_t* out = nullptr;
  uint64_t out_len = 0;

  // A NULL name.
  CHECK_EQ(gsp_call(nullptr, input.data(), input.size(), &out, &out_len), 4);
  CHECK(out != nullptr);
  CHECK_EQ(std::string(out, out + out_len), "gsp_call: the function name is NULL");
  gsp_free(out);

  // A NULL out. The call sets *out_len to 0.
  out_len = 123;
  CHECK_EQ(gsp_call("test.scale", input.data(), input.size(), nullptr, &out_len), 4);
  CHECK_EQ(out_len, 0);

  // A NULL out_len. The call sets *out to NULL.
  uint8_t marker = 0;
  out = &marker;
  CHECK_EQ(gsp_call("test.scale", input.data(), input.size(), &out, nullptr), 4);
  CHECK(out == nullptr);

  CHECK_EQ(gsp_call("test.scale", input.data(), input.size(), nullptr, nullptr), 4);
  CHECK_EQ(gsp_call(nullptr, nullptr, 0, nullptr, nullptr), 4);

  // A NULL input with the length 0 is an input with no arrays.
  CHECK_EQ(gsp_call("test.no_input", nullptr, 0, &out, &out_len), 0);
  CHECK(out != nullptr && out_len >= 16);
  gsp_free(out);

  gsp_free(nullptr);
}

TEST_CASE("dispatcher.output_arguments_are_always_set") {
  // The call replaces the values that the caller left in the output arguments.
  uint8_t marker = 0;
  for (const char* name : {"test.throw_error", "test.does_not_exist", "test.scale",
                           "test.throw_int"}) {
    uint8_t* out = &marker;
    uint64_t out_len = 999999;
    const int32_t status = gsp_call(name, nullptr, 0, &out, &out_len);
    CHECK(status >= 1 && status <= 4);
    CHECK(out != nullptr && out != &marker);
    CHECK(out_len > 0 && out_len < 200);
    gsp_free(out);
  }
}

TEST_CASE("dispatcher.gsp_list") {
  const support::Result result = support::call("gsp.list");
  CHECK_EQ(result.status, 0);
  const gsp::Reader reader(result.bytes.data(), result.bytes.size());
  CHECK(reader.names() == (std::vector<std::string>{"names"}));

  // All names are sorted and joined with '\n'. The built-in functions are included.
  const std::vector<std::string> expected = {
      "0.9",
      "a.b",
      "gsp.clear_caches",
      "gsp.describe",
      "gsp.echo",
      "gsp.info",
      "gsp.list",
      "test.add_twice",
      "test.no_input",
      "test.reserved_output",
      "test.scale",
      "test.throw_bad_alloc",
      "test.throw_bad_input",
      "test.throw_bad_utf8",
      "test.throw_error",
      "test.throw_int",
      "test.throw_runtime_error",
      "test.warn",
      "test.warn_bad_utf8",
      "test.warn_empty",
      "test.warn_long",
      "test.warn_many",
      "test.warn_maximum",
      "test.warn_multibyte_cut",
      "test.warn_newline",
      "test.warn_nul",
      "test.warn_replacement_expands",
      "test.warn_truncated_utf8",
      "test_2.with_digits_0.and_three.parts",
  };
  const std::vector<std::string> names = split_lines(reader.str("names"));
  CHECK(names == expected);
  CHECK(std::is_sorted(names.begin(), names.end()));

  CHECK(support::call("gsp.list", scale_input(1, 1.0)).bytes == result.bytes);
  CHECK_EQ(support::call("gsp.list", Bytes(16, 0)).status, 0);
  CHECK_EQ(support::call("gsp.info", Bytes(16, 0)).status, 0);
  CHECK_EQ(support::call("gsp.describe", Bytes(16, 0)).status, 0);
}

TEST_CASE("dispatcher.gsp_info") {
  const support::Result result = support::call("gsp.info");
  CHECK_EQ(result.status, 0);
  const gsp::Reader reader(result.bytes.data(), result.bytes.size());
  CHECK(reader.names() == (std::vector<std::string>{"core_version", "abi", "bundle_format"}));
  // The build passes the content of core/VERSION as GSP_CORE_VERSION.
  const std::string version = reader.str("core_version");
  CHECK_EQ(version, GSP_CORE_VERSION);
  CHECK(version != "unknown" && std::count(version.begin(), version.end(), '.') == 2);
  CHECK_EQ(reader.scalar<int32_t>("abi"), 2);
  CHECK_EQ(reader.scalar<int32_t>("abi"), gsp_abi_version());
  CHECK_EQ(reader.scalar<int32_t>("bundle_format"), 1);
}

TEST_CASE("dispatcher.gsp_echo") {
  // A bundle from the writer comes back with the same bytes.
  const Bytes sample = support::build(support::sample_specs());
  const support::Result result = support::call("gsp.echo", sample);
  CHECK_EQ(result.status, 0);
  CHECK(result.bytes == sample);

  // No input and an empty bundle give an empty bundle.
  const Bytes empty = gsp::Writer().to_bytes();
  CHECK(support::call("gsp.echo").bytes == empty);
  CHECK(support::call("gsp.echo", empty).bytes == empty);
  CHECK_EQ(support::call("gsp.echo").status, 0);

  // Core-only echo copying preserves reserved case and warning names.
  for (const std::string_view name : {"__fn", "__warnings"}) {
    const Bytes reserved = reserved_name_input(name);
    const support::Result reserved_echo = support::call("gsp.echo", reserved);
    CHECK_EQ(reserved_echo.status, 0);
    CHECK(reserved_echo.bytes == reserved);
  }

  // A bundle with a different layout: the data blocks are in the reverse order, and
  // 8 unused bytes follow the names. The entries are the same, so the echo has the
  // layout of the writer.
  gsp::Writer writer;
  const int32_t ab[4] = {1, 2, 3, 4};
  writer.add_i32("ab", ab, 2, 2);
  writer.add_scalar("c", 2.5);
  const Bytes canonical = writer.to_bytes();
  Bytes other(136, 0);
  std::memcpy(other.data(), canonical.data(), 104);
  std::memcpy(other.data() + 112, canonical.data() + 120, 8);
  std::memcpy(other.data() + 120, canonical.data() + 104, 16);
  support::put_u64(other, support::entry_field(0, support::kDataOff), 120);
  support::put_u64(other, support::entry_field(1, support::kDataOff), 112);
  const support::Result echo = support::call("gsp.echo", other);
  CHECK_EQ(echo.status, 0);
  CHECK(echo.bytes == canonical);
  const gsp::Reader in(other.data(), other.size());
  const gsp::Reader out(echo.bytes.data(), echo.bytes.size());
  CHECK(support::same_entries(in, out));
}
