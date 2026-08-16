#pragma once

#include <expected>
#include <string>

namespace sqlpp
{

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
