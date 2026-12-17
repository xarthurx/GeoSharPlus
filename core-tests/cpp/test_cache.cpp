#include <array>
#include <atomic>
#include <barrier>
#include <bit>
#include <cstdint>
#include <future>
#include <stdexcept>
#include <thread>
#include <vector>

#include "check.h"
#include "gsp/cache.h"

namespace {

gsp::CacheKey key_for(double first, double second = 2.0) {
  const double values[2] = {first, second};
  const gsp::ArrayView<double> view{values, 1, 2};
  return gsp::CacheKey().add(view).add_value(int32_t{7});
}

}

TEST_CASE("cache.keys_compare_dtype_shape_and_values") {
  const double values[2] = {1.0, 2.0};
  const gsp::CacheKey a = gsp::CacheKey().add(gsp::ArrayView<double>{values, 1, 2});
  const gsp::CacheKey b = gsp::CacheKey().add(gsp::ArrayView<double>{values, 1, 2});
  const gsp::CacheKey different_shape =
      gsp::CacheKey().add(gsp::ArrayView<double>{values, 2, 1});
  CHECK(a == b);
  CHECK(!(a == different_shape));
  CHECK_EQ(a.hash(), b.hash());

  double source[2] = {1.0, 2.0};
  const gsp::CacheKey copied = gsp::CacheKey().add(gsp::ArrayView<double>{source, 1, 2});
  const double original[2] = {1.0, 2.0};
  const gsp::CacheKey expected_copy =
      gsp::CacheKey().add(gsp::ArrayView<double>{original, 1, 2});
  source[0] = 99.0;
  CHECK(copied == expected_copy);

  const double one_double[1] = {1.0};
  const int64_t same_bytes[1] = {std::bit_cast<int64_t>(1.0)};
  const gsp::CacheKey double_key =
      gsp::CacheKey().add(gsp::ArrayView<double>{one_double, 1, 1});
  const gsp::CacheKey int64_key =
      gsp::CacheKey().add(gsp::ArrayView<int64_t>{same_bytes, 1, 1});
  CHECK(!(double_key == int64_key));

  const gsp::CacheKey count_a = gsp::CacheKey().add_value(size_t{4});
  const gsp::CacheKey count_b = gsp::CacheKey().add_value(size_t{4});
  const gsp::CacheKey different_count = gsp::CacheKey().add_value(size_t{5});
  const gsp::CacheKey enabled = gsp::CacheKey().add_value(true);
  const gsp::CacheKey byte_one = gsp::CacheKey().add_value(uint8_t{1});
  const gsp::CacheKey disabled = gsp::CacheKey().add_value(false);
  const gsp::CacheKey byte_zero = gsp::CacheKey().add_value(uint8_t{0});
  const gsp::CacheKey text_a = gsp::CacheKey().add_text("mesh");
  const gsp::CacheKey text_b = gsp::CacheKey().add_text("mesh");
  const gsp::CacheKey other_text = gsp::CacheKey().add_text("curve");
  CHECK(count_a == count_b);
  CHECK(!(count_a == different_count));
  CHECK(!(enabled == byte_one));
  CHECK(!(disabled == byte_zero));
  CHECK(text_a == text_b);
  CHECK(!(text_a == other_text));
}

TEST_CASE("cache.default_limit_is_four_entries") {
  gsp::Cache<int> cache;
  for (size_t i = 0; i < 5; ++i) {
    const gsp::CacheKey key = gsp::CacheKey().add_value(i);
    cache.get_or_make(key, [i] { return static_cast<int>(i); });
  }
  CHECK_EQ(cache.size(), 4);
}

TEST_CASE("cache.hit_and_miss") {
  gsp::Cache<int> cache;
  int builds = 0;
  const gsp::CacheKey first_key = key_for(1.0);
  const gsp::CacheKey second_key = key_for(2.0);
  const auto first = cache.get_or_make(first_key, [&] {
    ++builds;
    return 10;
  });
  const auto hit = cache.get_or_make(first_key, [&] {
    ++builds;
    return 11;
  });
  const auto miss = cache.get_or_make(second_key, [&] {
    ++builds;
    return 20;
  });
  CHECK(first == hit);
  CHECK_EQ(*first, 10);
  CHECK_EQ(*miss, 20);
  CHECK_EQ(builds, 2);
}

TEST_CASE("cache.factories_can_return_shared_values") {
  gsp::Cache<int> cache;
  const auto mutable_value = std::make_shared<int>(31);
  const auto mutable_result = cache.get_or_make(key_for(31.0), [mutable_value] {
    return mutable_value;
  });
  CHECK(mutable_result.get() == mutable_value.get());
  CHECK_EQ(*mutable_result, 31);

  const auto const_value = std::make_shared<const int>(32);
  const auto const_result = cache.get_or_make(key_for(32.0), [const_value] {
    return const_value;
  });
  CHECK(const_result.get() == const_value.get());
  CHECK_EQ(*const_result, 32);
}

TEST_CASE("cache.lru_evicts_the_least_recently_used_value") {
  gsp::Cache<int> cache(2);
  int builds = 0;
  const gsp::CacheKey a = key_for(1.0);
  const gsp::CacheKey b = key_for(2.0);
  const gsp::CacheKey c = key_for(3.0);
  auto make = [&builds](int value) {
    return [&builds, value] {
      ++builds;
      return value;
    };
  };
  cache.get_or_make(a, make(1));
  cache.get_or_make(b, make(2));
  cache.get_or_make(a, make(3));
  cache.get_or_make(c, make(4));
  CHECK_EQ(cache.size(), 2);
  cache.get_or_make(b, make(5));
  CHECK_EQ(builds, 4);
  CHECK_EQ(cache.size(), 2);
}

TEST_CASE("cache.factory_exception_does_not_poison_the_key") {
  gsp::Cache<int> cache;
  const gsp::CacheKey key = key_for(5.0);
  bool caught = false;
  try {
    cache.get_or_make(key, []() -> int { throw std::runtime_error("factory failed"); });
  } catch (const std::runtime_error& error) {
    caught = std::string_view(error.what()) == "factory failed";
  }
  CHECK(caught);
  CHECK_EQ(cache.size(), 0);
  const auto value = cache.get_or_make(key, [] { return 42; });
  CHECK_EQ(*value, 42);
  CHECK_EQ(cache.size(), 1);
}

TEST_CASE("cache.clear_discards_values_and_in_flight_results") {
  gsp::Cache<int> cache(4);
  const gsp::CacheKey key = key_for(8.0);
  const auto first = cache.get_or_make(key, [] { return 1; });
  CHECK_EQ(*first, 1);
  cache.clear();
  CHECK_EQ(cache.size(), 0);
  const auto second = cache.get_or_make(key, [] { return 2; });
  CHECK_EQ(*second, 2);

  const gsp::CacheKey in_flight_key = key_for(9.0);
  std::promise<void> started;
  std::promise<void> release;
  std::shared_future<void> release_signal = release.get_future().share();
  std::shared_ptr<const int> in_flight_value;
  std::thread worker([&] {
    in_flight_value = cache.get_or_make(in_flight_key, [&] {
      started.set_value();
      release_signal.wait();
      return 3;
    });
  });
  started.get_future().wait();
  cache.clear();
  const auto replacement = cache.get_or_make(in_flight_key, [] { return 4; });
  release.set_value();
  worker.join();
  CHECK_EQ(*in_flight_value, 3);
  CHECK_EQ(*replacement, 4);
  const auto cached_replacement = cache.get_or_make(in_flight_key, [] { return 5; });
  CHECK_EQ(*cached_replacement, 4);
  CHECK_EQ(cache.size(), 1);
}

TEST_CASE("cache.eight_threads_share_equal_keys_and_separate_different_keys") {
  gsp::Cache<int> cache(8);
  std::array<std::atomic<int>, 2> builds{};
  std::array<std::shared_ptr<const int>, 8> values{};
  const std::array<gsp::CacheKey, 2> keys = {key_for(1.0), key_for(2.0)};
  std::barrier start(8);
  std::vector<std::thread> threads;
  for (size_t i = 0; i < values.size(); ++i) {
    threads.emplace_back([&, i] {
      const size_t key_index = i % 2;
      start.arrive_and_wait();
      values[i] = cache.get_or_make(keys[key_index], [&, key_index] {
        ++builds[key_index];
        return static_cast<int>(key_index + 10);
      });
    });
  }
  for (std::thread& thread : threads) {
    thread.join();
  }
  CHECK_EQ(builds[0].load(), 1);
  CHECK_EQ(builds[1].load(), 1);
  for (size_t i = 0; i < values.size(); ++i) {
    CHECK(values[i] != nullptr);
    CHECK_EQ(*values[i], static_cast<int>(i % 2 + 10));
  }
  CHECK_EQ(cache.size(), 2);
}

namespace {

// Calls gsp.clear_caches and returns the number of caches that the library has.
int32_t clear_all_caches_through_the_abi() {
  uint8_t* out = nullptr;
  uint64_t length = 0;
  const int32_t status = gsp_call("gsp.clear_caches", nullptr, 0, &out, &length);
  int32_t count = -1;
  if (status == 0) {
    const gsp::Reader reader(out, length);
    count = reader.scalar<int32_t>("caches");
  }
  gsp_free(out);
  return count;
}

}

TEST_CASE("cache.gsp_clear_caches_clears_each_cache_that_exists") {
  gsp::Cache<int> first;
  gsp::Cache<int> second;
  (void)first.get_or_make(key_for(1.0), [] { return 1; });
  (void)second.get_or_make(key_for(2.0), [] { return 2; });
  int32_t with_temporary = 0;
  {
    gsp::Cache<int> temporary;
    (void)temporary.get_or_make(key_for(3.0), [] { return 3; });
    CHECK_EQ(first.size(), 1);
    with_temporary = clear_all_caches_through_the_abi();
    CHECK(with_temporary >= 3);
    CHECK_EQ(first.size(), 0);
    CHECK_EQ(second.size(), 0);
    CHECK_EQ(temporary.size(), 0);
  }

  // The destructor of a cache removes it from the list. A second call must not use it.
  (void)first.get_or_make(key_for(1.0), [] { return 4; });
  CHECK_EQ(clear_all_caches_through_the_abi(), with_temporary - 1);
  CHECK_EQ(first.size(), 0);
  const auto remade = first.get_or_make(key_for(1.0), [] { return 5; });
  CHECK_EQ(*remade, 5);
}

TEST_CASE("cache.a_large_key_is_one_key") {
  // The key of a mesh has many bytes. Equal bytes give a hit, and one changed byte gives a
  // miss, also in the last bytes that do not fill a word of 8 bytes.
  std::vector<int32_t> faces(30000);
  for (size_t i = 0; i < faces.size(); ++i) {
    faces[i] = static_cast<int32_t>(i * 7);
  }
  const auto key_of = [&faces] {
    return gsp::CacheKey().add(gsp::ArrayView<int32_t>{faces.data(), faces.size() / 3, 3});
  };
  gsp::Cache<int> cache;
  int builds = 0;
  const auto make = [&builds] { return ++builds; };
  CHECK_EQ(*cache.get_or_make(key_of(), make), 1);
  CHECK_EQ(*cache.get_or_make(key_of(), make), 1);
  faces.back() += 1;
  const gsp::CacheKey changed_last = key_of();
  CHECK_EQ(*cache.get_or_make(changed_last, make), 2);
  faces.back() -= 1;
  faces.front() += 1;
  CHECK_EQ(*cache.get_or_make(key_of(), make), 3);
  faces.front() -= 1;
  CHECK_EQ(*cache.get_or_make(key_of(), make), 1);
  CHECK_EQ(cache.size(), 3);
}

TEST_CASE("cache.the_oldest_key_leaves_when_many_keys_arrive") {
  // More keys than the capacity make the map grow and remove keys many times.
  gsp::Cache<int> cache(3);
  for (int i = 0; i < 200; ++i) {
    const auto value = cache.get_or_make(key_for(static_cast<double>(i)), [i] { return i; });
    CHECK_EQ(*value, i);
    CHECK(cache.size() <= 3);
  }
  int builds = 0;
  for (int i = 197; i < 200; ++i) {
    (void)cache.get_or_make(key_for(static_cast<double>(i)), [&builds] { return ++builds; });
  }
  CHECK_EQ(builds, 0);
  (void)cache.get_or_make(key_for(0.0), [&builds] { return ++builds; });
  CHECK_EQ(builds, 1);
}

int main(int argc, char** argv) {
  return check::run(argc, argv);
}
