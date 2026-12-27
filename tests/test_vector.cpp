#include "psyassert.h"
#include <atomic>
#include <list>
#include <stdexcept>
#include <type_traits>
#include <vector>

struct value {
  int n;

  explicit value(int& v) : n(v) {}
  explicit value(int&& v) : n(v + 10) {}
  value(const value&) = delete;
  value& operator=(const value&) = delete;
  value(value&& o) noexcept : n(o.n) { o.n = 0; }
  value& operator=(value&& o) noexcept {
    n = o.n;
    o.n = 0;
    return *this;
  }
};

struct resize_value {
  static inline int moves = 0;
  int n = 0;

  resize_value() = default;
  resize_value(const resize_value&) = default;
  resize_value& operator=(const resize_value&) = default;
  resize_value(resize_value&& other) noexcept : n(other.n) { ++moves; }
  resize_value& operator=(resize_value&& other) noexcept {
    n = other.n;
    ++moves;
    return *this;
  }
};

struct throwing_copy {
  static inline int copies_left = 0;
  static inline int live = 0;
  int n;

  throwing_copy() : throwing_copy(0) {}
  explicit throwing_copy(int value) : n(value) { ++live; }
  throwing_copy(const throwing_copy& other) : n(other.n) {
    if (copies_left == 0)
      throw 1;
    --copies_left;
    ++live;
  }
  ~throwing_copy() { --live; }
};

struct throwing_default {
  static inline int defaults_left = 0;
  static inline int live = 0;
  int n;

  throwing_default() : n(0) {
    if (defaults_left == 0)
      throw 1;
    --defaults_left;
    ++live;
  }
  explicit throwing_default(int value) : n(value) { ++live; }
  throwing_default(throwing_default&& other) noexcept : n(other.n) {
    other.n = -1;
    ++live;
  }
  ~throwing_default() { --live; }
};

static void test_resize_default_failure(bool grow) {
  std::vector<throwing_default> values;
  values.reserve(4);
  values.emplace_back(3);
  auto* data = values.data();
  const auto capacity = values.capacity();
  const auto size = grow ? capacity + 2 : values.size() + 2;
  throwing_default::defaults_left = 1;
#if defined(_LIBCPP_VERSION) && _LIBCPP_VERSION < 240000 &&                    \
    !defined(PSYCHICSTD_TEST_PSYCHICSTD)
  // Older libc++ keeps partially appended elements in place (LLVM #59293).
  if (!grow)
    throwing_default::defaults_left = 0;
#endif
  bool construction_failed = false;
  try {
    values.resize(size);
  } catch (int) {
    construction_failed = true;
  }
  psyassert(construction_failed);
  psyassert(values.data() == data && values.capacity() == capacity);
  psyassert(values.size() == 1 && values.front().n == 3);
  psyassert(throwing_default::live == 1);
}

static void test_resize_copy_failure() {
  std::vector<throwing_copy> values;
  values.reserve(2);
  values.emplace_back(3);
  values.emplace_back(4);
  auto* data = values.data();
  const auto capacity = values.capacity();
  throwing_copy::copies_left = 1;
  bool copy_failed = false;
  try {
    values.resize(capacity + 2);
  } catch (int) {
    copy_failed = true;
  }
  psyassert(copy_failed);
  psyassert(values.data() == data && values.capacity() == capacity);
  psyassert(values.size() == 2 && values[0].n == 3 && values[1].n == 4);
  psyassert(throwing_copy::live == 2);
}

static void test_reserve_exceptions() {
  std::vector<int> ints{1, 2};
  bool length_error = false;
  try {
    ints.reserve(ints.max_size() + 1);
  } catch (const std::length_error&) {
    length_error = true;
  }
  psyassert(length_error);
  psyassert((ints == std::vector<int>{1, 2}));

  std::vector<throwing_copy> values;
  values.reserve(2);
  values.emplace_back(3);
  values.emplace_back(4);
  auto* data = values.data();
  auto capacity = values.capacity();
  throwing_copy::copies_left = 1;
  bool copy_failed = false;
  try {
    values.reserve(capacity + 1);
  } catch (int) {
    copy_failed = true;
  }
  psyassert(copy_failed);
  psyassert(values.data() == data && values.capacity() == capacity);
  psyassert(values.size() == 2 && values[0].n == 3 && values[1].n == 4);
  psyassert(throwing_copy::live == 2);
}

int main() {
  test_reserve_exceptions();
  psyassert(throwing_copy::live == 0);
  test_resize_default_failure(false);
  psyassert(throwing_default::live == 0);
  test_resize_default_failure(true);
  psyassert(throwing_default::live == 0);
  test_resize_copy_failure();
  psyassert(throwing_copy::live == 0);

  int raw[] = {1, 2, 3};
  std::vector deduced_from_pointers(raw, raw + 3);
  static_assert(
      std::is_same_v<decltype(deduced_from_pointers), std::vector<int>>);
  psyassert((deduced_from_pointers == std::vector<int>{1, 2, 3}));

  std::list<double> source{1.5, 2.5, 3.5};
  std::vector deduced_from_iterators(source.begin(), source.end());
  static_assert(
      std::is_same_v<decltype(deduced_from_iterators), std::vector<double>>);
  psyassert((deduced_from_iterators == std::vector<double>{1.5, 2.5, 3.5}));

  std::vector<std::atomic<int>> atomics(2);
  psyassert(atomics[0].load() == 0);

  std::vector<char> zeroes(32);
  for (char c : zeroes)
    psyassert(c == '\0');

  std::vector<unsigned char> bytes(32, 0xa5);
  for (unsigned char c : bytes)
    psyassert(c == 0xa5);

  std::vector<int> v;
  v.erase(v.begin(), v.end());
  v.push_back(42);
  psyassert(v[0] == 42);

  std::vector<bool> bools{true, false, true};
  psyassert(
      std::hash<std::vector<bool>>{}(bools) ==
      std::hash<std::vector<bool>>{}(std::vector<bool>{true, false, true}));
  psyassert(std::erase(bools, true) == 2);
  psyassert((bools == std::vector<bool>{false}));

  int n = 1;
  std::vector<value> values;
  values.emplace_back(n);
  values.emplace_back(static_cast<int&&>(n));
  values.insert(values.begin(), value(n));
  values.emplace(values.begin() + 1, n);
  psyassert(values.size() == 4);
  psyassert(values[0].n == 1);
  psyassert(values[1].n == 1);
  psyassert(values[2].n == 1);
  psyassert(values[3].n == 11);

  std::vector<value> moved(static_cast<decltype(values)&&>(values));
  psyassert(moved.size() == 4);
  std::vector<value> other;
  other.swap(moved);
  psyassert(other.size() == 4);

  std::vector<resize_value> resized;
  for (int i = 0; i < 128; ++i) {
    resized.resize(resized.size() + 1);
    resized.back().n = i;
  }
  psyassert(resize_value::moves < 512);
  for (int i = 0; i < 128; ++i)
    psyassert(resized[i].n == i);

  resize_value::moves = 0;
  resize_value fill;
  fill.n = 42;
  std::vector<resize_value> resized_with_value;
  for (int i = 0; i < 128; ++i)
    resized_with_value.resize(resized_with_value.size() + 1, fill);
  psyassert(resize_value::moves < 512);
  for (const auto& item : resized_with_value)
    psyassert(item.n == 42);

  std::vector<int> erased{1, 2, 3, 2, 4};
  psyassert(std::erase(erased, 2) == 2);
  psyassert((erased == std::vector<int>{1, 3, 4}));

  int predicate_calls = 0;
  psyassert(std::erase_if(erased, [&](int item) {
              ++predicate_calls;
              return item != 3;
            }) == 2);
  psyassert(predicate_calls == 3);
  psyassert((erased == std::vector<int>{3}));

  std::vector<value> erased_values;
  erased_values.emplace_back(n);
  erased_values.emplace_back(n);
  erased_values.emplace_back(n);
  erased_values[1].n = 2;
  psyassert(std::erase_if(erased_values,
                          [](const value& item) { return item.n == 1; }) == 2);
  psyassert(erased_values.size() == 1);
  psyassert(erased_values[0].n == 2);
}
