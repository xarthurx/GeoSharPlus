// Native functions that only the tests use. The dispatcher tests call them by name.
#include <new>
#include <stdexcept>
#include <string>

#include "gsp/gsp.h"

// test.scale: a pure function for the status 0 tests and the thread test.
//   in:  x f64, each shape. factor f64 scalar, optional. The default is 2.
//   out: scaled f64 with the shape of x. sum f64 scalar. count i64 scalar. note string.
GSP_FUNCTION("test.scale", in, out,
             gsp::input("x", gsp::f64).cols(3),
             gsp::input_scalar("factor", gsp::f64).optional(),
             gsp::output("scaled", gsp::f64).cols(3).rows_of("x"),
             gsp::output_scalar("sum", gsp::f64),
             gsp::output_scalar("count", gsp::i64),
             gsp::output_string("note")) {
  const auto x = in.f64("x");
  const double factor = in.scalar_or<double>("factor", 2.0);
  double* scaled = out.alloc_f64("scaled", x.rows, x.cols);
  double sum = 0.0;
  for (size_t i = 0; i < x.size(); ++i) {
    scaled[i] = x[i] * factor;
    sum += scaled[i];
  }
  out.add_scalar("sum", sum);
  out.add_scalar("count", static_cast<int64_t>(x.size()));
  out.add_str("note", "scaled " + std::to_string(x.rows) + " rows");
}

// test.no_input reads nothing. It must work with a NULL input.
GSP_FUNCTION("test.no_input", in, out, gsp::output_scalar("answer", gsp::i32)) {
  out.add_scalar("answer", int32_t{42});
}

GSP_FUNCTION("test.throw_error", in, out,
             gsp::input_scalar("value", gsp::i32).optional()) {
  const int32_t value = in.scalar_or<int32_t>("value", 7);
  throw gsp::Error("the value " + std::to_string(value) + " is not valid");
}

GSP_FUNCTION("test.throw_bad_input", in, out) {
  throw gsp::BadInput("the test function rejects the input");
}

GSP_FUNCTION("test.throw_runtime_error", in, out) {
  throw std::runtime_error("boom");
}

GSP_FUNCTION("test.throw_int", in, out) {
  throw 42;
}

GSP_FUNCTION("test.throw_bad_alloc", in, out) {
  throw std::bad_alloc();
}

// A second array with the same name is a programming error.
GSP_FUNCTION("test.add_twice", in, out, gsp::output_scalar("a", gsp::f64)) {
  out.add_scalar("a", 1.0);
  out.add_scalar("a", 2.0);
}

// The message has the valid sequence C3 A9 and the byte FF, which is not valid UTF-8.
GSP_FUNCTION("test.throw_bad_utf8", in, out) {
  throw gsp::Error("caf\xC3\xA9 \xFF end");
}

// Names at the limits of the name rule [a-z0-9_]+(\.[a-z0-9_]+)+.
GSP_FUNCTION("a.b", in, out) {}
GSP_FUNCTION("0.9", in, out) {}
GSP_FUNCTION("test_2.with_digits_0.and_three.parts", in, out) {}
