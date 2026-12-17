// A small test helper for the core tests. It has no dependency.
//
//   TEST_CASE("group.name") {
//     CHECK_EQ(1 + 1, 2);
//   }
//   int main(int argc, char** argv) {
//     return check::run(argc, argv);
//   }
#pragma once

#include <atomic>
#include <cstdio>
#include <exception>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace check {

struct Case {
  const char* name;
  void (*run)();
};

inline std::vector<Case>& cases() {
  static std::vector<Case> list;
  return list;
}

inline std::atomic<int>& failures() {
  static std::atomic<int> count{0};
  return count;
}

struct Registration {
  Registration(const char* name, void (*run)()) {
    cases().push_back({name, run});
  }
};

inline void fail(const char* file, int line, const std::string& message) {
  ++failures();
  std::fprintf(stderr, "%s:%d: FAILED: %s\n", file, line, message.c_str());
}

// True for the integer types that std::cmp_equal accepts.
template <class T>
inline constexpr bool is_plain_integer =
    std::is_integral_v<T> && !std::is_same_v<T, bool> && !std::is_same_v<T, char> &&
    !std::is_same_v<T, wchar_t> && !std::is_same_v<T, char8_t> && !std::is_same_v<T, char16_t> &&
    !std::is_same_v<T, char32_t>;

// Compares two values. Two integers compare by value, also if only one has a sign.
template <class A, class B>
bool equal(const A& a, const B& b) {
  if constexpr (is_plain_integer<A> && is_plain_integer<B>) {
    return std::cmp_equal(a, b);
  } else {
    return a == b;
  }
}

// Returns a value as text for a failure message.
template <class T>
std::string show(const T& value) {
  if constexpr (std::is_same_v<T, bool>) {
    return value ? "true" : "false";
  } else if constexpr (std::is_enum_v<T>) {
    return std::to_string(static_cast<long long>(value));
  } else if constexpr (std::is_integral_v<T>) {
    return std::to_string(value);
  } else if constexpr (std::is_floating_point_v<T>) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.17g", static_cast<double>(value));
    return buffer;
  } else if constexpr (std::is_convertible_v<const T&, std::string_view>) {
    return '"' + std::string(std::string_view(value)) + '"';
  } else {
    return "<value>";
  }
}

// Runs the test cases and returns the exit code. Each argument is a prefix: a case runs
// if its name starts with one of the prefixes. With no argument, all cases run.
inline int run(int argc, char** argv) {
  int count = 0;
  for (const Case& test : cases()) {
    bool selected = argc <= 1;
    for (int i = 1; i < argc; ++i) {
      selected = selected || std::string_view(test.name).starts_with(argv[i]);
    }
    if (!selected) {
      continue;
    }
    ++count;
    const int before = failures();
    try {
      test.run();
    } catch (const std::exception& error) {
      fail(test.name, 0, std::string("unexpected exception: ") + error.what());
    } catch (...) {
      fail(test.name, 0, "unexpected exception of an unknown type");
    }
    std::printf("%s %s\n", failures() == before ? "ok    " : "FAILED", test.name);
  }
  if (count == 0) {
    std::fprintf(stderr, "No test case has a name that starts with an argument.\n");
    return 2;
  }
  std::printf("%d test cases, %d failed checks\n", count, failures().load());
  return failures() == 0 ? 0 : 1;
}

}  // namespace check

#define CHECK_JOIN2(A, B) A##B
#define CHECK_JOIN(A, B) CHECK_JOIN2(A, B)

// Defines and registers a test case.
#define TEST_CASE(NAME)                                                         \
  static void CHECK_JOIN(check_case_, __LINE__)();                              \
  static const ::check::Registration CHECK_JOIN(check_registration_, __LINE__)( \
      NAME, &CHECK_JOIN(check_case_, __LINE__));                                \
  static void CHECK_JOIN(check_case_, __LINE__)()

// Records a failure if CONDITION is false. The test case continues.
#define CHECK(CONDITION)                                 \
  do {                                                   \
    if (!(CONDITION)) {                                  \
      ::check::fail(__FILE__, __LINE__, #CONDITION);     \
    }                                                    \
  } while (false)

// Records a failure with the two values if ACTUAL is not equal to EXPECTED.
#define CHECK_EQ(ACTUAL, EXPECTED)                                                        \
  do {                                                                                    \
    const auto& check_actual = (ACTUAL);                                                  \
    const auto& check_expected = (EXPECTED);                                              \
    if (!::check::equal(check_actual, check_expected)) {                                  \
      ::check::fail(__FILE__, __LINE__,                                                   \
                    std::string(#ACTUAL " == " #EXPECTED ": the value is ") +             \
                        ::check::show(check_actual) + ", but the test expects " +         \
                        ::check::show(check_expected));                                   \
    }                                                                                     \
  } while (false)

// Records a failure if EXPRESSION does not throw TYPE with a message that contains TEXT.
#define CHECK_THROWS(EXPRESSION, TYPE, TEXT)                                              \
  do {                                                                                    \
    std::string check_problem = "no exception. The test expects " #TYPE;                  \
    try {                                                                                 \
      (void)(EXPRESSION);                                                                 \
    } catch (const TYPE& check_error) {                                                   \
      const std::string check_what = check_error.what();                                  \
      check_problem.clear();                                                              \
      if (check_what.find(TEXT) == std::string::npos) {                                   \
        check_problem = "the message \"" + check_what + "\" does not contain \"" +        \
                        std::string(TEXT) + "\"";                                         \
      }                                                                                   \
    } catch (...) {                                                                       \
      check_problem = "an exception of a different type. The test expects " #TYPE;        \
    }                                                                                     \
    if (!check_problem.empty()) {                                                         \
      ::check::fail(__FILE__, __LINE__, #EXPRESSION ": " + check_problem);                \
    }                                                                                     \
  } while (false)
