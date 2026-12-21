// Tests of the declaration faults of SPEC section 6.
//
// Each function of this file has a signature with one declaration fault. A registry with a
// fault makes each call fail, and the message names all faults. This file is thus its own
// executable, and one call shows the fault of each function.
#include <cstdio>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

namespace {

// One function with a declaration fault, and the fault text that the registry must report.
struct FaultCase {
  const char* function;
  const char* fault;
};

std::vector<FaultCase>& fault_cases() {
  static std::vector<FaultCase> cases;
  return cases;
}

struct AddFaultCase {
  AddFaultCase(const char* function, const char* fault) {
    fault_cases().push_back({function, fault});
  }
};

gsp::Param no_columns() {
  gsp::Param param = gsp::input("A", gsp::f64);
  param.columns_requested = true;
  return param;
}

gsp::Param too_many_columns() {
  gsp::Param param = gsp::input("A", gsp::f64);
  param.columns_requested = true;
  param.column_counts = {1, 2, 3, 4, 5};
  return param;
}

gsp::Param long_name() {
  static const std::string name(256, 'x');
  return gsp::input(name.c_str(), gsp::f64);
}

}  // namespace

// Defines the function "test.fault.<ID>" with the given parameters, and records the fault
// text that its signature must give.
#define FAULT_CASE(ID, FAULT, ...)                                              \
  GSP_FUNCTION("test.fault." #ID, in, out, __VA_ARGS__) {}                      \
  static const AddFaultCase add_fault_case_##ID{"test.fault." #ID, FAULT};

// Array names.
FAULT_CASE(two_inputs_with_one_name, "two declarations use array \"A\"",
           gsp::input("A", gsp::f64), gsp::input("A", gsp::i32))
FAULT_CASE(two_outputs_with_one_name, "two declarations use array \"answer\"",
           gsp::output_scalar("answer", gsp::i32), gsp::output_scalar("answer", gsp::i32))
FAULT_CASE(array_with_the_name_of_a_ragged_array,
           "two declarations use array \"groups.values\"",
           gsp::input_ragged("groups"), gsp::input("groups.values", gsp::i32))
FAULT_CASE(empty_name, "array name is empty, too long, or starts with __",
           gsp::input("", gsp::f64))
FAULT_CASE(long_name, "array name is empty, too long, or starts with __", long_name())
FAULT_CASE(reserved_name, "array name is empty, too long, or starts with __",
           gsp::input("__internal", gsp::f64))
// Without a name, the arrays would be ".values" and ".offsets".
FAULT_CASE(ragged_without_a_name, "array name is empty, too long, or starts with __",
           gsp::input_ragged(""))
// The byte 0xFF is not valid in UTF-8.
FAULT_CASE(name_that_is_not_utf8, "array name is not valid UTF-8",
           gsp::input("bad\xFFname", gsp::f64))
// A mesh prefix follows the same rule.
FAULT_CASE(mesh_prefix_that_is_not_utf8, "array name is not valid UTF-8",
           gsp::output_mesh("\xC3"))

// A property on a parameter to which it does not apply.
FAULT_CASE(rows_on_a_string, "rows property does not apply to string",
           gsp::input_string("label").rows(2))
FAULT_CASE(cols_on_a_string, "cols property does not apply to string",
           gsp::input_string("text").cols(1))
FAULT_CASE(rows_of_on_a_scalar, "rows_of or index_of property does not apply to scalar",
           gsp::input_scalar("A", gsp::f64).rows_of("B"))
FAULT_CASE(index_of_on_a_scalar, "rows_of or index_of property does not apply to scalar",
           gsp::input_scalar("A", gsp::f64).index_of("B"))
FAULT_CASE(any_value_on_a_string,
           "any_value property does not apply to string with this dtype",
           gsp::input_string("text").any_value())
FAULT_CASE(any_value_on_integers,
           "any_value property does not apply to array with this dtype",
           gsp::input("A", gsp::i32).any_value())
FAULT_CASE(triangles_on_an_array, "triangles property does not apply to array",
           gsp::input_points("V").triangles())
FAULT_CASE(quads_on_an_array, "quads property does not apply to array",
           gsp::input("F", gsp::i32).quads())
FAULT_CASE(triangles_with_other_columns, "triangles property requires exactly 3 columns",
           gsp::input_mesh().triangles().cols(3, 4))
FAULT_CASE(quads_with_other_columns, "quads property requires exactly 4 columns",
           gsp::input_mesh().quads().cols(3))
FAULT_CASE(triangles_then_quads, "triangles and quads properties cannot be combined",
           gsp::input_mesh().triangles().quads())
FAULT_CASE(quads_then_triangles, "triangles and quads properties cannot be combined",
           gsp::input_mesh().quads().triangles())
FAULT_CASE(index_of_on_floats, "index_of requires an i32 or i64 array",
           gsp::input_points("V"), gsp::input("I", gsp::f64).index_of("V"))
FAULT_CASE(or_none_without_index_of, "or_none requires index_of",
           gsp::input("I", gsp::i32).or_none(-1))
FAULT_CASE(or_none_on_floats, "or_none requires i32 or i64 indices",
           gsp::input_points("V"),
           gsp::input("I", gsp::f64).index_of("V").or_none(-1))
FAULT_CASE(or_none_nonnegative, "or_none value must be negative",
           gsp::input_points("V"),
           gsp::input("I", gsp::i32).index_of("V").or_none(0u))
FAULT_CASE(or_none_i32_value_out_of_range, "or_none value must fit the i32 dtype range",
           gsp::input_points("V"),
           gsp::input("I", gsp::i32).index_of("V").or_none(
               std::numeric_limits<int64_t>::min()))
FAULT_CASE(or_none_ragged_value_out_of_range,
           "or_none value must fit the i32 dtype range",
           gsp::input_points("V"),
           gsp::input_ragged("groups").index_of("V").or_none(
               std::numeric_limits<int64_t>::min()))
FAULT_CASE(or_none_unsigned_value_above_int64,
           "or_none value must be negative",
           gsp::input_points("V"),
           gsp::input("I", gsp::i64).index_of("V").or_none(
               std::numeric_limits<uint64_t>::max()))
FAULT_CASE(fractional_integer_range,
           "integer range bounds must use integer values within the dtype range",
           gsp::input_scalar("count", gsp::i32).range(0.5, 10.0))
FAULT_CASE(integer_range_above_dtype,
           "integer range bounds must use integer values within the dtype range",
           gsp::input_scalar("count", gsp::i32).range(
               0, std::numeric_limits<int32_t>::max() + int64_t{1}))
FAULT_CASE(unsigned_i64_range_above_dtype,
           "integer range bounds must use integer values within the dtype range",
           gsp::input_scalar("wide", gsp::i64).range(
               uint64_t{0}, std::numeric_limits<uint64_t>::max()))
FAULT_CASE(floating_range_on_i64,
           "integer range bounds must use integer values within the dtype range",
           gsp::input_scalar("wide", gsp::i64).range(0.0, 1e18))
FAULT_CASE(i32_scalar_without_value_policy,
           "integer scalar input \"count\" needs a declaration: add .range(min, max) for a size or a count, or .any_value() if each value of the dtype is valid, for example a seed",
           gsp::input_scalar("count", gsp::i32))
FAULT_CASE(i64_scalar_without_value_policy,
           "integer scalar input \"seed\" needs a declaration: add .range(min, max) for a size or a count, or .any_value() if each value of the dtype is valid, for example a seed",
           gsp::input_scalar("seed", gsp::i64))
FAULT_CASE(i32_scalar_with_range_and_any_value,
           "integer scalar input \"count\" cannot use both .range() and .any_value()",
           gsp::input_scalar("count", gsp::i32).range(0, 10).any_value())
FAULT_CASE(i64_scalar_with_any_value_and_range,
           "integer scalar input \"seed\" cannot use both .range() and .any_value()",
           gsp::input_scalar("seed", gsp::i64).any_value().range(-2, 2))
FAULT_CASE(integer_range_on_f64,
           "floating-point range bounds must use floating-point values",
           gsp::input_scalar("wide", gsp::f64).range(0, 1))
FAULT_CASE(f32_range_above_dtype,
           "range bounds must be within the f32 dtype range",
           gsp::input_scalar("value", gsp::f32).range(0.0, 1e39))

// Column counts.
FAULT_CASE(no_column_count, "cols has no permitted column count", no_columns())
FAULT_CASE(five_column_counts, "cols has more than four permitted column counts",
           too_many_columns())
FAULT_CASE(zero_column_count, "cols contains a zero column count",
           gsp::input("A", gsp::f64).cols(0))

// rows_of and index_of of an input.
FAULT_CASE(input_rows_of_no_array, "rows_of does not name a second input array",
           gsp::input("A", gsp::f64).rows_of("missing"))
FAULT_CASE(input_index_of_no_array, "index_of does not name a second input array",
           gsp::input("A", gsp::i32).index_of("missing"))
FAULT_CASE(input_rows_of_itself, "rows_of cannot refer to its own array",
           gsp::input("A", gsp::f64).rows_of("A"))
FAULT_CASE(input_index_of_itself, "index_of cannot refer to its own array",
           gsp::input("I", gsp::i32).index_of("I"))
FAULT_CASE(input_rows_of_an_optional_array, "rows_of target is optional",
           gsp::input_points("V").optional(), gsp::input("S", gsp::f64).rows_of("V"))
FAULT_CASE(input_index_of_an_optional_array, "index_of target is optional",
           gsp::input_points("V").optional(), gsp::input("I", gsp::i32).index_of("V"))

// rows_of and index_of of an output.
FAULT_CASE(output_rows_of_no_array, "rows_of does not name a second array",
           gsp::output("S", gsp::f64).rows_of("missing"))
FAULT_CASE(output_index_of_no_array, "index_of does not name a second array",
           gsp::output("I", gsp::i32).index_of("missing"))
FAULT_CASE(output_rows_of_itself, "rows_of cannot refer to its own array",
           gsp::output("S", gsp::f64).rows_of("S"))
FAULT_CASE(output_index_of_itself, "index_of cannot refer to its own array",
           gsp::output("I", gsp::i32).index_of("I"))
FAULT_CASE(output_rows_of_an_optional_array, "rows_of target is optional",
           gsp::output("S", gsp::f64).rows_of("V"), gsp::output_points("V").optional())
FAULT_CASE(output_index_of_an_optional_array, "index_of target is optional",
           gsp::output("I", gsp::i32).index_of("V"), gsp::output_points("V").optional())

TEST_CASE("signature_fault.each_declaration_fault_is_a_registry_fault") {
  CHECK_EQ(fault_cases().size(), size_t{53});

  // Each call fails, also a call of a built-in function.
  const support::Result result = support::call("gsp.list");
  CHECK_EQ(result.status, 4);
  const std::string text = result.text();
  CHECK(text.starts_with("the native library has a registration fault: "));

  for (const FaultCase& fault_case : fault_cases()) {
    const std::string expected = std::string("function \"") + fault_case.function +
                                 "\" has a declaration fault: " + fault_case.fault;
    if (text.find(expected) == std::string::npos) {
      // The check below fails. This line names the case in the test output.
      std::fprintf(stderr, "missing fault: %s\n", expected.c_str());
    }
    CHECK(text.find(expected) != std::string::npos);
  }
}

TEST_CASE("signature_fault.a_function_with_a_fault_is_not_called") {
  // The same message, with each function name. No function with a fault runs.
  const support::Result result = support::call("test.fault.empty_name");
  CHECK_EQ(result.status, 4);
  CHECK(result.text().starts_with("the native library has a registration fault: "));
}

int main(int argc, char** argv) {
  return check::run(argc, argv);
}
