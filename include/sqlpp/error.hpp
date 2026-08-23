#pragma once

#include <concepts>
#include <expected>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>

namespace sqlpp
{

/** @brief Diagnostic information for a failed SQLite or sqlpp operation. */
struct ErrorContext
{
    std::string operation{};
    std::string sql{};
    std::source_location location{};
    std::optional<int> column{};
    std::optional<int> parameter{};
};

/** @brief Diagnostic information for a failed SQLite or sqlpp operation. */
struct Error
{
    int code{};
    int extended_code{};
    std::string message{};
    ErrorContext context{};
};

/** @brief Formats all available diagnostic fields for display. */
[[nodiscard]] std::string format_error(const Error& error);

template <typename T>
using Result = std::expected<T, Error>;

} // namespace sqlpp

namespace sqlpp::utils
{
/** @brief get the typename as text form */
template <typename T>
constexpr std::string_view
type_name()
{
    if constexpr (std::same_as<T, char>)                    return "char";
    else if constexpr (std::same_as<T, signed char>)        return "signed char";
    else if constexpr (std::same_as<T, unsigned char>)      return "unsigned char";
    else if constexpr (std::same_as<T, short>)              return "short";
    else if constexpr (std::same_as<T, unsigned short>)     return "unsigned short";
    else if constexpr (std::same_as<T, int>)                return "int";
    else if constexpr (std::same_as<T, unsigned int>)       return "unsigned int";
    else if constexpr (std::same_as<T, long>)               return "long";
    else if constexpr (std::same_as<T, unsigned long>)      return "unsigned long";
    else if constexpr (std::same_as<T, long long>)          return "long long";
    else if constexpr (std::same_as<T, unsigned long long>) return "unsigned long long";
    else                                                    return "unknown integer type";
}
} // namespace sqlpp::utils
