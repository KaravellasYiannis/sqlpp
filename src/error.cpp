#include <sqlpp/error.hpp>

#include <sqlite3.h>

#include <format>
#include <string>
#include <string_view>

namespace sqlpp
{

std::string_view
to_string(Operation operation) noexcept
{
    switch (operation)
    {
    case Operation::open:           return "open";
    case Operation::prepare:        return "prepare";
    case Operation::bind:           return "bind";
    case Operation::execute:        return "execute";
    case Operation::step:           return "step";
    case Operation::reset:          return "reset";
    case Operation::clear_bindings: return "clear bindings";
    case Operation::read:           return "read";
    case Operation::unknown:        return "operation";
    }

    return "operation";
}

std::string_view
to_string(ErrorKind kind) noexcept
{
    switch (kind)
    {
    case ErrorKind::sqlite_failure:             return "SQLite failure";
    case ErrorKind::adapter_conversion:         return "adapter conversion";
    case ErrorKind::unknown_parameter:          return "unknown parameter";
    case ErrorKind::parameter_count_mismatch:   return "parameter count mismatch";
    case ErrorKind::column_out_of_range:        return "column out of range";
    case ErrorKind::no_current_row:             return "no current row";
    case ErrorKind::unexpected_null:            return "unexpected NULL";
    case ErrorKind::sql_too_large:              return "SQL too large";
    case ErrorKind::no_statement:               return "no statement";
    case ErrorKind::multiple_statements:        return "multiple statements";
    case ErrorKind::result_rows_not_allowed:    return "result rows not allowed";
    }

    return "unknown error";
}

std::string
format_error(const Error& error)
{
    std::string output = std::format(
        "sqlpp: {} failed\nKind: {}\nMessage: {}",
        to_string(error.context.operation),
        to_string(error.kind),
        error.message);

    if (error.kind == ErrorKind::sqlite_failure && error.sqlite_code)
    {
        output += std::format(
            "\nSQLite code: {} ({})",
            *error.sqlite_code,
            sqlite3_errstr(*error.sqlite_code));
    }
    if (*error.context.location.file_name() != '\0')
    {
        output += std::format(
            "\nLocation: {}:{}",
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
