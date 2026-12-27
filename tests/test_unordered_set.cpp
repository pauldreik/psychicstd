#include "psyassert.h"
#include <cstddef>
#include <memory>
#include <unordered_set>
#include <utility>

struct stateful_hash {
  int state;
  std::size_t operator()(int value) const { return value + state; }
};

struct stateful_equal {
  int state;
  bool operator()(int a, int b) const { return a + state == b + state; }
};

struct allocation_state {
  std::size_t allocated = 0;
  int constructed = 0;
};

template <typename T> struct tracking_allocator {
  using value_type = T;
  allocation_state* state;

  explicit tracking_allocator(allocation_state& value) : state(&value) {}
  template <typename U>
  tracking_allocator(const tracking_allocator<U>& other) : state(other.state) {}
  T* allocate(std::size_t n) {
    auto* p = std::allocator<T>{}.allocate(n);
    state->allocated += n;
    return p;
  }
  void deallocate(T* p, std::size_t n) {
    state->allocated -= n;
    std::allocator<T>{}.deallocate(p, n);
  }
  template <typename U, typename... Args> void construct(U* p, Args&&... args) {
    std::construct_at(p, std::forward<Args>(args)...);
    ++state->constructed;
  }
  template <typename U>
  bool operator==(const tracking_allocator<U>& other) const {
    return state == other.state;
  }
};

static void test_allocator_operations() {
  allocation_state first, second;
  {
    using alloc = tracking_allocator<int>;
    using set =
        std::unordered_set<int, std::hash<int>, std::equal_to<int>, alloc>;
    set original{alloc(first)};
    int key = 42;
    psyassert(original.insert(key).second);
    psyassert(original.emplace(7).second);
    psyassert(first.constructed == 2);
    auto [existing, inserted] = original.emplace(key);
    psyassert(!inserted && *existing == key && original.size() == 2);

    set moved(std::move(original), alloc(second));
    psyassert(moved.get_allocator() == alloc(second));
    psyassert(moved.size() == 2 && moved.contains(42) && moved.contains(7));
    psyassert(second.constructed == 2);
    psyassert(moved.erase(42) == 1);
  }
  psyassert(first.allocated == 0 && second.allocated == 0);
}

static void test_emplace_uses_constructed_key() {
#if defined(PSYCHICSTD_TEST_PSYCHICSTD)
  // Some system STLs also look up the argument before constructing the key.
  struct emplace_key {
    int value;

    explicit emplace_key(int v) : value(v) {}
    emplace_key(emplace_key& other) : value(other.value + 1) {}
    emplace_key(const emplace_key&) = default;
    emplace_key(emplace_key&&) = default;
    bool operator==(const emplace_key&) const = default;
  };

  struct emplace_key_hash {
    std::size_t operator()(const emplace_key& key) const { return key.value; }
  };
  std::unordered_set<emplace_key, emplace_key_hash> set;
  psyassert(set.emplace(1).second);
  emplace_key original(1);
  auto [it, inserted] = set.emplace(original);
  psyassert(inserted && it->value == 2);
  psyassert(set.contains(emplace_key(2)));
#endif
}

static void test_erase_iterator() {
  struct key {
    int value;
  };
  struct hash {
    const bool* enabled;
    std::size_t operator()(const key& k) const {
#if defined(__cpp_exceptions)
      if (!*enabled)
        throw 1;
#endif
      return k.value;
    }
  };
  struct equal {
    bool operator()(const key& a, const key& b) const {
      return a.value == b.value;
    }
  };

  bool hash_enabled = true;
  std::unordered_set<key, hash, equal> set(16, hash{&hash_enabled});
  auto first = set.emplace(key{3}).first;
  auto second = set.emplace(key{7}).first;
  auto next = first;
  ++next;
  hash_enabled = false;
  psyassert(set.erase(first) == next && set.size() == 1);
  psyassert(set.erase(second) == set.end() && set.empty());
}

static void test_erase_if() {
  std::unordered_set<int> set{1, 2, 3, 4, 5};
  psyassert(std::erase_if(set, [](int value) { return value % 2 == 0; }) == 2);
  psyassert(set.size() == 3);
  psyassert(set.contains(1) && set.contains(3) && set.contains(5));
  psyassert(std::erase_if(set, [](int) { return false; }) == 0);
  psyassert(std::erase_if(set, [](int) { return true; }) == 3);
  psyassert(set.empty());

  std::unordered_multiset<int> multiset{1, 2, 2, 3, 2};
  psyassert(std::erase_if(multiset, [](int value) { return value == 2; }) == 3);
  psyassert(multiset.size() == 2);
  psyassert(multiset.count(1) == 1 && multiset.count(3) == 1);
}

int main() {
  test_erase_iterator();
  test_erase_if();
  test_allocator_operations();
  test_emplace_uses_constructed_key();

  std::unordered_set<int> s;
  psyassert(s.max_load_factor() == 1.0f);
  s.reserve(100);
  psyassert(s.bucket_count() >= 100);
  s.insert(42);
  psyassert(s.count(42) == 1);
  psyassert(s.contains(42));
  psyassert(!s.contains(41));

  std::unordered_multiset<int> a{1, 1, 2};
  const auto& const_a = a;
  psyassert(const_a.max_load_factor() == 1.0f);
  std::unordered_multiset<int> b{2, 1, 1};
  psyassert(a == b);
  auto one = a.find(1);
  psyassert(one != a.end());
  a.erase(one);
  psyassert(a.count(1) == 1);
  a.insert(1);
  b.insert(2);
  psyassert(!(a == b));

  std::unordered_set<int, stateful_hash, stateful_equal> original(
      123, stateful_hash{7}, stateful_equal{9});
  original.insert(42);
  psyassert(original.bucket_count() >= 123);

  auto copy = original;
  psyassert(copy.hash_function().state == 7);
  psyassert(copy.key_eq().state == 9);
  psyassert(copy.count(42) == 1);

  auto moved = static_cast<decltype(copy)&&>(copy);
  psyassert(moved.hash_function().state == 7);
  psyassert(moved.key_eq().state == 9);
  psyassert(moved.count(42) == 1);
}
