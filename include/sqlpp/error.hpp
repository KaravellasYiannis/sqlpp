#pragma once

#include <expected>
#include <string>

namespace sqlpp
{

/** @brief Diagnostic information for a failed SQLite or sqlpp operation. */
struct Error
{
    int code{};
    int extended_code{};

    std::string message{};
    std::string operation{};
    std::string sql{};
};

template <typename T>
using Result = std::expected<T, Error>;

} // namespace sqlpp
