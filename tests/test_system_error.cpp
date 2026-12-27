// Error enum factories are found by ADL despite these names.
int make_error_code;
int make_error_condition;

#include "psyassert.h"
#include <cerrno>
#include <cstring>
#include <string>
#include <system_error>
#include <type_traits>

namespace custom {
enum class error { failed = 42 };
enum class condition { failed = 43 };
std::error_code make_error_code(error value) {
  return {static_cast<int>(value), std::generic_category()};
}
std::error_condition make_error_condition(condition value) {
  return {static_cast<int>(value), std::generic_category()};
}
}

template <> struct std::is_error_code_enum<custom::error> : std::true_type {};
template <>
struct std::is_error_condition_enum<custom::condition> : std::true_type {};

struct forwarding_category : std::error_category {
  const char* name() const noexcept override { return "forwarding"; }
  std::string message(int) const override { return "forwarded error"; }
  std::error_condition
  default_error_condition(int value) const noexcept override {
    return {value, std::generic_category()};
  }
};

struct category_lifetime_check {
  const std::error_category* generic = nullptr;
  const std::error_category* system = nullptr;

  ~category_lifetime_check() {
    psyassert(std::string(generic->name()) == "generic");
    psyassert(std::string(system->name()) == "system");
  }
};

category_lifetime_check categories_after_main;

int main() {
  static_assert(std::is_error_condition_enum_v<std::errc>);
  psyassert(std::make_error_code(std::errc::value_too_large).value() ==
            static_cast<int>(std::errc::value_too_large));
  std::error_condition invalid = std::errc::invalid_argument;
  psyassert(invalid.value() == EINVAL);
  psyassert(invalid.category() == std::generic_category());
  psyassert(std::make_error_condition(std::errc::result_out_of_range).value() ==
            ERANGE);

  psyassert(&std::generic_category() == &std::generic_category());
  psyassert(&std::system_category() == &std::system_category());
  psyassert(&std::generic_category() != &std::system_category());
  psyassert(std::string(std::generic_category().name()) == "generic");
  psyassert(std::string(std::system_category().name()) == "system");
  categories_after_main.generic = &std::generic_category();
  categories_after_main.system = &std::system_category();

  auto ec = std::error_code(EDOM, std::generic_category());
  psyassert(ec.value() == EDOM);
  psyassert(ec.category() == std::generic_category());
  psyassert(static_cast<bool>(ec));
  psyassert(!std::error_code());
  std::error_code custom_error = custom::error::failed;
  psyassert(custom_error.value() == 42);
  psyassert(std::system_error(custom::error::failed).code() == custom_error);
  std::error_condition custom_condition = custom::condition::failed;
  psyassert(custom_condition.value() == 43);

  // Category messages come from strerror (fmt relies on this via
  // fmt::format_system_error, which compares against system_error::what()).
  std::string sys_msg = std::strerror(EDOM);
  psyassert(ec.message() == sys_msg);
  psyassert(std::system_category().message(EDOM) == sys_msg);

  // what() convention shared by libstdc++/libc++: "<what_arg>: <message>".
  psyassert(std::string(std::system_error(ec, "test").what()) ==
            "test: " + sys_msg);
  psyassert(std::string(std::system_error(EDOM, std::generic_category(), "test")
                            .what()) == "test: " + sys_msg);
  psyassert(std::string(std::system_error(ec).what()) == sys_msg);

  // system_error is catchable as runtime_error with the composed message.
  bool caught = false;
  try {
    throw std::system_error(ec, "test error");
  } catch (const std::runtime_error& e) {
    caught = std::string(e.what()) == "test error: " + sys_msg;
  } catch (...) {
  }
  psyassert(caught);

  psyassert(std::system_error(ec, "test").code() == ec);

  std::error_condition condition(EDOM, std::generic_category());
  psyassert(condition.value() == EDOM);
  psyassert(condition.category() == std::generic_category());
  psyassert(ec == condition);
  psyassert(ec.default_error_condition() == condition);

  const forwarding_category category;
  const std::error_code forwarded(EDOM, category);
  static_assert(noexcept(forwarded.default_error_condition()));
  psyassert(forwarded.default_error_condition() == condition);

  ec.assign(EINVAL, category);
  psyassert(ec == std::error_code(EINVAL, category));
  ec.clear();
  psyassert(ec == std::error_code());

  condition.assign(ERANGE, category);
  psyassert(condition == std::error_condition(ERANGE, category));
  condition.clear();
  psyassert(condition == std::error_condition());
}
