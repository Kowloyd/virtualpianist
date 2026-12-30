#pragma once
/// \file Result.h  Value-or-error return type for operations that can fail on user data.
#include <string>
#include <utility>
#include <variant>

namespace va {

struct Error { std::string message; };

/// Holds either a T or an Error. Used instead of exceptions at module boundaries.
template <typename T>
class [[nodiscard]] Result {
public:
    Result(T value) : data_(std::move(value)) {}
    Result(Error error) : data_(std::move(error)) {}
    [[nodiscard]] bool ok() const noexcept { return std::holds_alternative<T>(data_); }
    explicit operator bool() const noexcept { return ok(); }
    T& value() & { return std::get<T>(data_); }
    const T& value() const& { return std::get<T>(data_); }
    T&& value() && { return std::get<T>(std::move(data_)); }
    [[nodiscard]] const std::string& error() const { return std::get<Error>(data_).message; }
private:
    std::variant<T, Error> data_;
};

/// Success-or-error for operations without a return value.
using Status = Result<std::monostate>;
inline Status okStatus() { return Status{std::monostate{}}; }

} // namespace va
