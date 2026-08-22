#include <sqlpp/statement.hpp>
#include <sqlite3.h>

#include <string>
#include <utility>

namespace sqlpp
{

Statement::Statement(Statement&& other) noexcept
    : statement_(std::exchange(other.statement_, nullptr)) {}

Statement&
Statement::operator=(Statement&& other) noexcept
{
    if (this != &other)
    {
        if (statement_)
        {
            sqlite3_finalize(statement_);
        }
        statement_ = std::exchange(other.statement_, nullptr);
    }
    return *this;
}

Statement::~Statement()
{
    if (statement_)
    {
        sqlite3_finalize(statement_);
    }
}

Error
Statement::make_error(int code, std::string_view operation) const
{
    sqlite3* database = sqlite3_db_handle(statement_);
    const char* sql = sqlite3_sql(statement_);

    return {
        .code = code,
        .extended_code = database
            ? sqlite3_extended_errcode(database)
            : code,
        .message = database
            ? sqlite3_errmsg(database)
            : sqlite3_errstr(code),
        .operation = std::string{operation},
        .sql = sql ? sql : "",
    };
}

int
Statement::parameter_count() const noexcept
{
    return sqlite3_bind_parameter_count(statement_);
}

Result<bool>
Statement::step()
{
    const int result = sqlite3_step(statement_);
    if (result == SQLITE_ROW)
    {
        return true;
    }
    if (result == SQLITE_DONE)
    {
        return false;
    }
    return std::unexpected(make_error(result, "step"));
}

Result<void>
Statement::reset()
{
    const int reset_result = sqlite3_reset(statement_);
    if (reset_result != SQLITE_OK)
    {
        return std::unexpected(make_error(reset_result, "reset"));
    }

    return {};
}
Result<void>
Statement::clear_bindings()
{

    const int clear_result = sqlite3_clear_bindings(statement_);
    if (clear_result != SQLITE_OK)
    {
        return std::unexpected(make_error(clear_result, "clear bindings"));
    }

    return {};
}

Result<int>
Statement::parameter_index(std::string_view name) const
{
    std::string parameter;
    if (!name.empty() &&
        (name.front() == ':' || name.front() == '@' || name.front() == '$'))
    {
        parameter = name;
    }
    else
    {
        parameter = ':';
        parameter += name;
    }

    const int index = sqlite3_bind_parameter_index(statement_, parameter.c_str());
    if (index == 0)
    {
        const char* sql = sqlite3_sql(statement_);
        return std::unexpected(Error{
            .code = SQLITE_RANGE,
            .extended_code = SQLITE_RANGE,
            .message = "Unknown SQL parameter: " + parameter,
            .operation = "bind",
            .sql = sql ? sql : "",
        });
    }
    return index;
}

Result<void>
Statement::validate_parameter_count(std::size_t supplied) const
{
    const auto expected = static_cast<std::size_t>(parameter_count());
    if (supplied == expected)
    {
        return {};
    }

    const char* sql = sqlite3_sql(statement_);

    return std::unexpected(Error{
        .code = SQLITE_RANGE,
        .extended_code = SQLITE_RANGE,
        .message = "Expected " + std::to_string(expected) +
                   " SQL parameter(s), received " + std::to_string(supplied),
        .operation = "bind",
        .sql = sql ? sql : "",
    });
}

Result<RowView>
Statement::current_row() const
{
    if (sqlite3_data_count(statement_) == 0)
    {
        const char* sql = sqlite3_sql(statement_);
        return std::unexpected(Error{
            .code = SQLITE_MISUSE,
            .extended_code = SQLITE_MISUSE,
            .message = "No current row is available",
            .operation = "read",
            .sql = sql ? sql : "",
        });
    }

    return RowView{statement_};
}

Error
Statement::make_adapter_error(AdapterError error, std::string_view operation) const
{
    if (error.source == AdapterErrorSource::sqlite)
    {
        return make_error(error.code, operation);
    }

    const char* sql = statement_ ? sqlite3_sql(statement_) : nullptr;

    return {
        .code = error.code,
        .extended_code = error.code,
        .message = std::move(error.message),
        .operation = std::string{operation},
        .sql = sql ? sql : "",
    };
}

} // namespace sqlpp
