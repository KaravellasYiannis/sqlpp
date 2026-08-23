#include <sqlpp/error.hpp>

#include <sqlite3.h>

#include <format>
#include <string>

namespace sqlpp
{

std::string
format_error(const Error& error)
{
    std::string output = std::format(
        "SQLPP {} error\nMessage: {}\nCode: {} ({})",
        error.context.operation.empty() ? "operation" : error.context.operation,
        error.message,
        error.code,
        sqlite3_errstr(error.code));

    if (error.extended_code != error.code)
    {
        output += std::format("\nExtended code: {}", error.extended_code);
    }
    if (*error.context.location.file_name() != '\0')
    {
        output += std::format(
            "\nAt: {}:{}",
            error.context.location.file_name(),
            error.context.location.line());
    }
    if (!error.context.sql.empty())
    {
        output += "\nSQL: " + error.context.sql;
    }
    if (error.context.column)
    {
        output += std::format("\nColumn: {}", *error.context.column);
    }
    if (error.context.parameter)
    {
        output += std::format("\nParameter: {}", *error.context.parameter);
    }

    return output;
}

} // namespace sqlpp
