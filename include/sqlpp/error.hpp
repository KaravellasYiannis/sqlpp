#pragma once

#include <concepts>
#include <expected>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>

namespace sqlpp
{

/** @brief Operation being performed at the current context. */
enum class Operation
{
    unknown,
    open,
    prepare,
    bind,
    execute,
    step,
    reset,
    clear_bindings,
    read,
};

/** @brief possible error kinds. */
enum class ErrorKind
{
    sqlite_failure,
    adapter_conversion,
    unknown_parameter,
    parameter_count_mismatch,
    column_out_of_range,
    no_current_row,
    unexpected_null,
    sql_too_large,
    no_statement,
    multiple_statements,
    result_rows_not_allowed,
};

/** @brief Diagnostic information for a failed SQLite or sqlpp operation. */
struct ErrorContext
{
    Operation operation{Operation::unknown};
    std::string sql{};
    std::source_location location{};
    std::optional<int> column{};
    std::optional<int> parameter{};
};

/** @brief Diagnostic information for a failed SQLite or sqlpp operation. */
struct Error
{
    ErrorKind kind{};
    std::optional<int> sqlite_code{}; // Native SQLite result code
    std::string message{};
    ErrorContext context{};
};

[[nodiscard]] std::string_view to_string(Operation operation) noexcept;
[[nodiscard]] std::string_view to_string(ErrorKind kind) noexcept;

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
    else if constexpr (std::same_as<T, float>)              return "float";
    else if constexpr (std::same_as<T, double>)             return "double";
    else if constexpr (std::same_as<T, long double>)        return "long double";
    else                                                    return "unknown type";
}
} // namespace sqlpp::utils
