// A test of gsp_call from many threads at the same time. Each output must be equal to
// the output of the same call from one thread.
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

using support::Bytes;

namespace {

struct Call {
  const char* name;
  Bytes input;
  support::Result expected;
};

// The input of test.scale with `rows` rows of 3 values.
Bytes scale_input(size_t rows, double factor) {
  std::vector<double> x(rows * 3);
  for (size_t i = 0; i < x.size(); ++i) {
    x[i] = static_cast<double>(i) * 0.25 + factor;
  }
  gsp::Writer writer;
  writer.add_f64("x", x.data(), rows, 3);
  writer.add_scalar("factor", factor);
  return writer.to_bytes();
}

bool same(const support::Result& a, const support::Result& b) {
  return a.status == b.status && a.bytes == b.bytes;
}

}  // namespace

TEST_CASE("threads.concurrent_calls_give_the_reference_output") {
  // The calls: a pure function with 16 inputs of different sizes, the built-in
  // functions, and three error paths.
  std::vector<Call> calls;
  for (size_t i = 0; i < 16; ++i) {
    calls.push_back({"test.scale", scale_input(i * 37 % 200, 0.5 + static_cast<double>(i)), {}});
  }
  calls.push_back({"gsp.list", {}, {}});
  calls.push_back({"gsp.info", {}, {}});
  calls.push_back({"gsp.echo", support::build(support::sample_specs()), {}});
  calls.push_back({"test.throw_error", {}, {}});
  calls.push_back({"test.scale", {}, {}});
  calls.push_back({"test.does_not_exist", {}, {}});

  // The reference outputs come from this thread.
  for (Call& call : calls) {
    call.expected = support::call(call.name, call.input);
  }
  CHECK_EQ(calls[0].expected.status, 0);
  CHECK_EQ(calls[15].expected.status, 0);
  CHECK_EQ(calls[16].expected.status, 0);
  CHECK_EQ(calls[19].expected.status, 1);
  CHECK_EQ(calls[20].expected.status, 3);
  CHECK_EQ(calls[21].expected.status, 2);

  constexpr int kThreads = 8;
  constexpr int kIterations = 400;
  std::atomic<int> done{0};
  std::atomic<int> different{0};
  std::vector<std::thread> threads;
  for (int t = 0; t < kThreads; ++t) {
    threads.emplace_back([&calls, &done, &different, t] {
      for (int i = 0; i < kIterations; ++i) {
        const Call& call = calls[static_cast<size_t>(t * 7 + i) % calls.size()];
        if (!same(support::call(call.name, call.input), call.expected)) {
          ++different;
        }
        ++done;
      }
    });
  }
  for (std::thread& thread : threads) {
    thread.join();
  }
  CHECK_EQ(done.load(), kThreads * kIterations);
  CHECK_EQ(different.load(), 0);
}
