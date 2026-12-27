#include <cstdio>
#include <string.h>
#include <system_error>

namespace std {

void __throw_lock_error(bool deadlock) {
  _PSYCHICSTD_THROW(system_error(
      make_error_code(deadlock ? errc::resource_deadlock_would_occur
                               : errc::operation_not_permitted)));
}

error_category::~error_category() = default;

error_condition error_category::default_error_condition(int ev) const noexcept {
  return error_condition(ev, *this);
}

bool error_category::equivalent(
    int code, const error_condition& condition) const noexcept {
  return default_error_condition(code) == condition;
}

bool error_category::equivalent(const error_code& code,
                                int condition) const noexcept {
  return *this == code.category() && code.value() == condition;
}

namespace {

// POSIX strerror_r returns int; glibc's GNU variant returns char*.
const char* strerror_result(int, const char* buffer) { return buffer; }
const char* strerror_result(const char* result, const char*) { return result; }

string errno_message(int value) {
  char buffer[128] = "";
  return string(
      strerror_result(::strerror_r(value, buffer, sizeof(buffer)), buffer));
}

class generic_category_type final : public error_category {
public:
  const char* name() const noexcept override { return "generic"; }
  string message(int value) const override { return errno_message(value); }
};

class system_category_type final : public error_category {
public:
  const char* name() const noexcept override { return "system"; }
  string message(int value) const override { return errno_message(value); }
};

string build_what(const error_code& code, const char* message) {
  string result;
  if (message && *message) {
    result = message;
    result += ": ";
  }
  result += code.message();
  return result;
}

}

const error_category& system_category() noexcept {
  // Category references must remain valid during static destruction.
  static const auto* category = new system_category_type;
  return *category;
}

const error_category& generic_category() noexcept {
  // Category references must remain valid during static destruction.
  static const auto* category = new generic_category_type;
  return *category;
}

void error_condition::assign(int value,
                             const error_category& category) noexcept {
  val_ = value;
  cat_ = &category;
}

void error_condition::clear() noexcept { assign(0, generic_category()); }

string error_condition::message() const { return cat_->message(val_); }

void error_code::assign(int value, const error_category& category) noexcept {
  val_ = value;
  cat_ = &category;
}

void error_code::clear() noexcept { assign(0, system_category()); }

error_condition error_code::default_error_condition() const noexcept {
  return cat_->default_error_condition(val_);
}

string error_code::message() const { return cat_->message(val_); }

system_error::system_error(error_code code, const string& message)
    : system_error(code, message.c_str()) {}

system_error::system_error(error_code code, const char* message)
    : runtime_error(build_what(code, message)), ec_(code) {}

system_error::system_error(error_code code)
    : runtime_error(code.message()), ec_(code) {}

system_error::system_error(int value, const error_category& category,
                           const string& message)
    : system_error(error_code(value, category), message) {}

system_error::system_error(int value, const error_category& category,
                           const char* message)
    : system_error(error_code(value, category), message) {}

system_error::system_error(int value, const error_category& category)
    : system_error(error_code(value, category)) {}

system_error::~system_error() noexcept = default;

}
