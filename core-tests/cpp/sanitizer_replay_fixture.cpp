#include <atomic>
#include <cassert>
#include <cstdint>
#include <vector>

#include "gsp/cache.h"
#include "gsp/gsp.h"

GSP_FUNCTION("sanitizer.clean", in, out,
             gsp::input("x", gsp::i32).cols(1),
             gsp::output("y", gsp::i32).cols(1).rows_of("x")) {
  const auto x = in.i32("x");
  out.add_i32("y", x.data, x.rows, x.cols);
}

GSP_FUNCTION("sanitizer.recorded_oob", in, out,
             gsp::input("x", gsp::i32).cols(1),
             gsp::output_scalar("y", gsp::i32)) {
  const auto x = in.i32("x");
  out.add_scalar("y", x[x.size()]);
}

GSP_FUNCTION("sanitizer.changed_oob", in, out,
             gsp::input("x", gsp::i32).cols(1),
             gsp::output_scalar("y", gsp::i32)) {
  const auto x = in.i32("x");
  if (x.size() == 0) {
    throw gsp::Error("x has no values");
  }
  const size_t index = static_cast<uint8_t>(x[0]);
  const std::vector<int32_t> values{10, 20};
  out.add_scalar("y", values[index]);
}

GSP_FUNCTION("sanitizer.signed_overflow", in, out,
             gsp::input("x", gsp::i32).cols(1).rows(2),
             gsp::output_scalar("y", gsp::i32)) {
  const auto x = in.i32("x");
  out.add_scalar("y", x[0] + x[1]);
}

GSP_FUNCTION("sanitizer.never_returns", in, out,
             gsp::output_scalar("y", gsp::i32)) {
  std::atomic_uint64_t count{0};
  for (;;) {
    count.fetch_add(1, std::memory_order_relaxed);
  }
}

GSP_FUNCTION("sanitizer.timeout_on_9", in, out,
             gsp::input_scalar("x", gsp::i32).any_value(),
             gsp::output_scalar("y", gsp::i32)) {
  const std::int32_t x = in.scalar<std::int32_t>("x");
  if (x == 9) {
    std::atomic_uint64_t count{0};
    for (;;) {
      count.fetch_add(1, std::memory_order_relaxed);
    }
  }
  out.add_scalar("y", x);
}

GSP_FUNCTION("sanitizer.stop_on_7", in, out,
             gsp::input_scalar("x", gsp::i32).any_value(),
             gsp::output_scalar("y", gsp::i32)) {
  const std::int32_t x = in.scalar<std::int32_t>("x");
  if (x == 7) {
    const std::vector<std::int32_t> values{1};
    out.add_scalar("y", values[values.size()]);
  } else {
    out.add_scalar("y", x);
  }
}

GSP_FUNCTION("sanitizer.stop_on_9", in, out,
             gsp::input_scalar("x", gsp::i32).any_value(),
             gsp::output_scalar("y", gsp::i32)) {
  const std::int32_t x = in.scalar<std::int32_t>("x");
  if (x == 9) {
    const std::vector<std::int32_t> values{1};
    out.add_scalar("y", values[values.size()]);
  } else {
    out.add_scalar("y", x);
  }
}

GSP_FUNCTION("sanitizer.cache_hit_oob", in, out,
             gsp::input("key", gsp::i32).cols(1),
             gsp::input_scalar("mode", gsp::i32).range(0, 1),
             gsp::output_scalar("y", gsp::i32)) {
  const auto key = in.i32("key");
  const std::int32_t mode = in.scalar<std::int32_t>("mode");
  static gsp::Cache<std::vector<std::int32_t>> cache;
  bool made = false;
  const auto value = cache.get_or_make(gsp::CacheKey().add(key), [&] {
    made = true;
    return std::vector<std::int32_t>{42};
  });
  if (mode == 1 && !made) {
    out.add_scalar("y", (*value)[value->size()]);
  } else {
    out.add_scalar("y", (*value)[0]);
  }
}

GSP_FUNCTION("sanitizer.assertion", in, out,
             gsp::input_scalar("x", gsp::i32).any_value(),
             gsp::output_scalar("y", gsp::i32)) {
  const std::int32_t x = in.scalar<std::int32_t>("x");
  assert(x != 1 && "assertion on changed input");
  out.add_scalar("y", x);
}
