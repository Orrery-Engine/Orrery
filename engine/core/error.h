#pragma once

#include <string>
#include <utility>
#include <variant>

namespace orrery {
inline constexpr int trial = 1;

struct Error {
    std::string code, path, detail, want, got;
};

struct Ok {};

// Asking for the side that isn't there is a programmer's mistake, and std::get throws.
template <class T> class Result {
public:
    Result(T value) : held(std::move(value)) {}
    Result(Error error) : held(std::move(error)) {}

    bool ok() const { return std::holds_alternative<T>(held); }
    const T& value() const { return std::get<T>(held); }
    T& value() { return std::get<T>(held); }
    const Error& error() const { return std::get<Error>(held); }

private:
    std::variant<T, Error> held;
};

} // namespace orrery
