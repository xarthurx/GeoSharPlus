#include <string>
#include <vector>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

namespace {

#if GSP_SIGNATURE_FAULT == 5
gsp::Param no_columns() {
  gsp::Param param = gsp::input("A", gsp::f64);
  param.columns_requested = true;
  return param;
}
#elif GSP_SIGNATURE_FAULT == 6
gsp::Param too_many_columns() {
  gsp::Param param = gsp::input("A", gsp::f64);
  param.columns_requested = true;
  param.column_counts = {1, 2, 3, 4, 5};
  return param;
}
#elif GSP_SIGNATURE_FAULT == 2
gsp::Param long_name() {
  static const std::string name(256, 'x');
  return gsp::input(name.c_str(), gsp::f64);
}
#endif

}

#if GSP_SIGNATURE_FAULT == 0
GSP_FUNCTION("test.signature_fault", in, out,
             gsp::input("A", gsp::f64),
             gsp::input("A", gsp::i32)) {}
#define EXPECTED_FAULT "two declarations use array \"A\""
#elif GSP_SIGNATURE_FAULT == 1
GSP_FUNCTION("test.signature_fault", in, out, gsp::input("", gsp::f64)) {}
#define EXPECTED_FAULT "array name is empty, too long, or starts with __"
#elif GSP_SIGNATURE_FAULT == 2
GSP_FUNCTION("test.signature_fault", in, out, long_name()) {}
#define EXPECTED_FAULT "array name is empty, too long, or starts with __"
#elif GSP_SIGNATURE_FAULT == 3
GSP_FUNCTION("test.signature_fault", in, out, gsp::input("__internal", gsp::f64)) {}
#define EXPECTED_FAULT "array name is empty, too long, or starts with __"
#elif GSP_SIGNATURE_FAULT == 4
GSP_FUNCTION("test.signature_fault", in, out, gsp::input_string("label").rows(2)) {}
#define EXPECTED_FAULT "rows property does not apply to string"
#elif GSP_SIGNATURE_FAULT == 5
GSP_FUNCTION("test.signature_fault", in, out, no_columns()) {}
#define EXPECTED_FAULT "cols has no permitted column count"
#elif GSP_SIGNATURE_FAULT == 6
GSP_FUNCTION("test.signature_fault", in, out, too_many_columns()) {}
#define EXPECTED_FAULT "cols has more than four permitted column counts"
#elif GSP_SIGNATURE_FAULT == 7
GSP_FUNCTION("test.signature_fault", in, out, gsp::input("A", gsp::f64).cols(0)) {}
#define EXPECTED_FAULT "cols contains a zero column count"
#elif GSP_SIGNATURE_FAULT == 8
GSP_FUNCTION("test.signature_fault", in, out, gsp::input("A", gsp::f64).rows_of("missing")) {}
#define EXPECTED_FAULT "rows_of does not name a second input array"
#elif GSP_SIGNATURE_FAULT == 9
GSP_FUNCTION("test.signature_fault", in, out, gsp::input("A", gsp::i32).index_of("missing")) {}
#define EXPECTED_FAULT "index_of does not name a second input array"
#elif GSP_SIGNATURE_FAULT == 10
GSP_FUNCTION("test.signature_fault", in, out,
             gsp::input_points("V"),
             gsp::input("I", gsp::f64).index_of("V")) {}
#define EXPECTED_FAULT "index_of requires an i32 or i64 array"
#elif GSP_SIGNATURE_FAULT == 11
GSP_FUNCTION("test.signature_fault", in, out,
             gsp::input_points("V").optional(),
             gsp::input("S", gsp::f64).rows_of("V")) {}
#define EXPECTED_FAULT "rows_of target is optional"
#elif GSP_SIGNATURE_FAULT == 12
GSP_FUNCTION("test.signature_fault", in, out, gsp::input("A", gsp::f64).rows_of("A")) {}
#define EXPECTED_FAULT "rows_of cannot refer to its own array"
#elif GSP_SIGNATURE_FAULT == 13
GSP_FUNCTION("test.signature_fault", in, out,
             gsp::input_ragged("groups"),
             gsp::input("groups.values", gsp::i32)) {}
#define EXPECTED_FAULT "two declarations use array \"groups.values\""
#elif GSP_SIGNATURE_FAULT == 14
GSP_FUNCTION("test.signature_fault", in, out, gsp::input_string("text").cols(1)) {}
#define EXPECTED_FAULT "cols property does not apply to string"
#elif GSP_SIGNATURE_FAULT == 15
GSP_FUNCTION("test.signature_fault", in, out, gsp::input_scalar("A", gsp::f64).rows_of("B")) {}
#define EXPECTED_FAULT "rows_of or index_of property does not apply to scalar"
#elif GSP_SIGNATURE_FAULT == 16
GSP_FUNCTION("test.signature_fault", in, out, gsp::input_scalar("A", gsp::f64).index_of("B")) {}
#define EXPECTED_FAULT "rows_of or index_of property does not apply to scalar"
#elif GSP_SIGNATURE_FAULT == 17
GSP_FUNCTION("test.signature_fault", in, out, gsp::input_string("text").any_value()) {}
#define EXPECTED_FAULT "any_value property does not apply to string with this dtype"
#elif GSP_SIGNATURE_FAULT == 18
GSP_FUNCTION("test.signature_fault", in, out, gsp::input("A", gsp::i32).any_value()) {}
#define EXPECTED_FAULT "any_value property does not apply to array with this dtype"
#elif GSP_SIGNATURE_FAULT == 19
GSP_FUNCTION("test.signature_fault", in, out, gsp::input_points("V").triangles()) {}
#define EXPECTED_FAULT "triangles property does not apply to array"
#elif GSP_SIGNATURE_FAULT == 20
GSP_FUNCTION("test.signature_fault", in, out, gsp::input("I", gsp::i32).index_of("I")) {}
#define EXPECTED_FAULT "index_of cannot refer to its own array"
#elif GSP_SIGNATURE_FAULT == 21
GSP_FUNCTION("test.signature_fault", in, out,
             gsp::input_points("V").optional(),
             gsp::input("I", gsp::i32).index_of("V")) {}
#define EXPECTED_FAULT "index_of target is optional"
#elif GSP_SIGNATURE_FAULT == 22
GSP_FUNCTION("test.signature_fault", in, out, gsp::output("S", gsp::f64).rows_of("missing")) {}
#define EXPECTED_FAULT "rows_of does not name a second array"
#elif GSP_SIGNATURE_FAULT == 23
GSP_FUNCTION("test.signature_fault", in, out, gsp::output("I", gsp::i32).index_of("missing")) {}
#define EXPECTED_FAULT "index_of does not name a second array"
#elif GSP_SIGNATURE_FAULT == 24
GSP_FUNCTION("test.signature_fault", in, out, gsp::output("S", gsp::f64).rows_of("S")) {}
#define EXPECTED_FAULT "rows_of cannot refer to its own array"
#elif GSP_SIGNATURE_FAULT == 25
GSP_FUNCTION("test.signature_fault", in, out, gsp::output("I", gsp::i32).index_of("I")) {}
#define EXPECTED_FAULT "index_of cannot refer to its own array"
#elif GSP_SIGNATURE_FAULT == 26
GSP_FUNCTION("test.signature_fault", in, out,
             gsp::output("S", gsp::f64).rows_of("V"),
             gsp::output_points("V").optional()) {}
#define EXPECTED_FAULT "rows_of target is optional"
#elif GSP_SIGNATURE_FAULT == 27
GSP_FUNCTION("test.signature_fault", in, out,
             gsp::output("I", gsp::i32).index_of("V"),
             gsp::output_points("V").optional()) {}
#define EXPECTED_FAULT "index_of target is optional"
#elif GSP_SIGNATURE_FAULT == 28
GSP_FUNCTION("test.signature_fault", in, out,
             gsp::output_scalar("answer", gsp::i32),
             gsp::output_scalar("answer", gsp::i32)) {}
#define EXPECTED_FAULT "two declarations use array \"answer\""
#elif GSP_SIGNATURE_FAULT == 29
// Without a name, the arrays would be ".values" and ".offsets".
GSP_FUNCTION("test.signature_fault", in, out, gsp::input_ragged("")) {}
#define EXPECTED_FAULT "array name is empty, too long, or starts with __"
#elif GSP_SIGNATURE_FAULT == 30
// The byte 0xFF is not valid in UTF-8.
GSP_FUNCTION("test.signature_fault", in, out, gsp::input("bad\xFFname", gsp::f64)) {}
#define EXPECTED_FAULT "array name is not valid UTF-8"
#elif GSP_SIGNATURE_FAULT == 31
// A mesh prefix follows the same rule.
GSP_FUNCTION("test.signature_fault", in, out, gsp::output_mesh("\xC3")) {}
#define EXPECTED_FAULT "array name is not valid UTF-8"
#endif

TEST_CASE("signature_fault.is_a_registry_fault") {
  const support::Result result = support::call("test.signature_fault");
  CHECK_EQ(result.status, 4);
  CHECK(result.text().starts_with("the native library has a registration fault: "));
  CHECK(result.text().find("function \"test.signature_fault\"") != std::string::npos);
  CHECK(result.text().find(EXPECTED_FAULT) != std::string::npos);
}

int main(int argc, char** argv) {
  return check::run(argc, argv);
}
