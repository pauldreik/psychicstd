#include "psyassert.h"
#include <concepts>
#include <iterator>

using Function = void();
using ConstFunction = void() const;

int main() {
  static_assert(std::same_as<int, int>);
  static_assert(std::convertible_to<void, void>);
  static_assert(!std::convertible_to<ConstFunction, void>);
  static_assert(std::convertible_to<Function, Function&&>);
  static_assert(std::contiguous_iterator<int*>);
  static_assert(std::contiguous_iterator<const int*>);
  static_assert(!std::contiguous_iterator<void*>);
  static_assert(!std::contiguous_iterator<Function*>);
  static_assert(!std::contiguous_iterator<std::reverse_iterator<int*>>);
}
