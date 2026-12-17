// A separate executable with registrations that are not valid. While the registry has a
// fault, each gsp_call must return INTERNAL_ERROR with a message that names all faults.
#include <cstdint>
#include <string>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

// A valid function. It must not run in this executable.
GSP_FUNCTION("test.valid", in, out, gsp::output_scalar("answer", gsp::i32)) {
  out.add_scalar("answer", int32_t{1});
}

// The same name two times.
GSP_FUNCTION("test.twice", in, out) {}
GSP_FUNCTION("test.twice", in, out) {}

// Names that do not match [a-z0-9_]+(\.[a-z0-9_]+)+.
GSP_FUNCTION("Bad Name", in, out) {}
GSP_FUNCTION("Bad Signature Name", in, out, gsp::input("", gsp::f64)) {}
GSP_FUNCTION("nodot", in, out) {}
GSP_FUNCTION("test.Upper", in, out) {}
GSP_FUNCTION("test.", in, out) {}
GSP_FUNCTION(".test", in, out) {}
GSP_FUNCTION("test..two_dots", in, out) {}
GSP_FUNCTION("test.with-dash", in, out) {}
GSP_FUNCTION("", in, out) {}

// The prefix "gsp." is reserved for the core.
GSP_FUNCTION("gsp.custom", in, out) {}
GSP_FUNCTION("gsp.list", in, out) {}

// A registrar accepts NULL and does not throw.
[[maybe_unused]] static const gsp::Registrar null_registration(nullptr, nullptr);

TEST_CASE("registry_faults.each_call_is_an_internal_error") {
  const char* faults[] = {
      "the function name \"test.twice\" is registered two times",
      "the function name \"Bad Name\" is not valid",
      "the function name \"Bad Signature Name\" is not valid",
      "function \"Bad Signature Name\" has a declaration fault: array name is empty, too long, or starts with __",
      "the function name \"nodot\" is not valid",
      "the function name \"test.Upper\" is not valid",
      "the function name \"test.\" is not valid",
      "the function name \".test\" is not valid",
      "the function name \"test..two_dots\" is not valid",
      "the function name \"test.with-dash\" is not valid",
      "the function name \"\" is not valid",
      "the function name \"gsp.custom\" uses the reserved prefix \"gsp.\"",
      "the function name \"gsp.list\" uses the reserved prefix \"gsp.\"",
      "a registration has a NULL name or a NULL function",
  };
  gsp::Writer writer;
  writer.add_scalar("x", 1.0);
  const support::Bytes input = writer.to_bytes();

  // The built-in functions, a valid function, an unknown function and a malformed input.
  for (const char* name : {"gsp.list", "gsp.info", "gsp.echo", "test.valid", "test.twice",
                           "test.unknown", "Bad Name"}) {
    for (const support::Bytes& bytes : {support::Bytes(), input, support::Bytes(16, 0)}) {
      const support::Result result = support::call(name, bytes);
      CHECK_EQ(result.status, 4);
      const std::string text = result.text();
      CHECK(text.starts_with("the native library has a registration fault: "));
      for (const char* fault : faults) {
        if (text.find(fault) == std::string::npos) {
          check::fail(__FILE__, __LINE__, std::string("the message does not name: ") + fault);
        }
      }
    }
  }

  // The message has no fault for the valid name.
  CHECK(support::call("gsp.list").text().find("test.valid") == std::string::npos);
}

TEST_CASE("registry_faults.the_other_exports_still_work") {
  CHECK_EQ(gsp_abi_version(), 2);
  gsp_free(nullptr);
  // NULL arguments are still safe.
  uint64_t out_len = 5;
  CHECK_EQ(gsp_call("gsp.list", nullptr, 0, nullptr, &out_len), 4);
  CHECK_EQ(out_len, 0);
}

int main(int argc, char** argv) {
  return check::run(argc, argv);
}
