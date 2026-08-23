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
Statement::make_error(
    int code,
    std::string_view operation,
    ErrorContext context) const
{
    sqlite3* database = sqlite3_db_handle(statement_);
    const char* sql = sqlite3_sql(statement_);
    context.operation = operation;
    context.sql = sql ? sql : "";

    return {
        .code = code,
        .extended_code = database
            ? sqlite3_extended_errcode(database)
            : code,
        .message = database
            ? sqlite3_errmsg(database)
            : sqlite3_errstr(code),
        .context = std::move(context),
    };
}

int
Statement::parameter_count() const noexcept
{
    return sqlite3_bind_parameter_count(statement_);
}

Result<bool>
Statement::step(ErrorContext context)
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
    return std::unexpected(make_error(result, "step", std::move(context)));
}

Result<void>
Statement::reset(ErrorContext context)
{
    const int reset_result = sqlite3_reset(statement_);
    if (reset_result != SQLITE_OK)
    {
        return std::unexpected(
            make_error(reset_result, "reset", std::move(context)));
    }

    return {};
}
Result<void>
Statement::clear_bindings(ErrorContext context)
{

    const int clear_result = sqlite3_clear_bindings(statement_);
    if (clear_result != SQLITE_OK)
    {
        return std::unexpected(
            make_error(clear_result, "clear bindings", std::move(context)));
    }

    return {};
}

Result<int>
Statement::parameter_index(
    std::string_view name,
    ErrorContext context) const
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
        context.operation = "bind";
        context.sql = sql ? sql : "";
        return std::unexpected(Error{
            .code = SQLITE_RANGE,
            .extended_code = SQLITE_RANGE,
            .message = "Unknown SQL parameter: " + parameter,
            .context = std::move(context),
        });
    }
    return index;
}

Result<void>
Statement::validate_parameter_count(
    std::size_t supplied,
    ErrorContext context) const
{
    const auto expected = static_cast<std::size_t>(parameter_count());
    if (supplied == expected)
    {
        return {};
    }

    const char* sql = sqlite3_sql(statement_);
    context.operation = "bind";
    context.sql = sql ? sql : "";

    return std::unexpected(Error{
        .code = SQLITE_RANGE,
        .extended_code = SQLITE_RANGE,
        .message = "Expected " + std::to_string(expected) +
                   " SQL parameter(s), received " + std::to_string(supplied),
        .context = std::move(context),
    });
}

Result<RowView>
Statement::current_row(ErrorContext context) const
{
    if (sqlite3_data_count(statement_) == 0)
    {
        const char* sql = sqlite3_sql(statement_);
        context.operation = "read";
        context.sql = sql ? sql : "";
        return std::unexpected(Error{
            .code = SQLITE_MISUSE,
            .extended_code = SQLITE_MISUSE,
            .message = "No current row is available",
            .context = std::move(context),
        });
    }

    return RowView{statement_};
}

Error
Statement::make_adapter_error(
    AdapterError error,
    std::string_view operation,
    int parameter,
    ErrorContext context) const
{
    context.parameter = parameter;
    if (error.source == AdapterErrorSource::sqlite)
    {
        return make_error(error.code, operation, std::move(context));
    }

    const char* sql = statement_ ? sqlite3_sql(statement_) : nullptr;
    context.operation = operation;
    context.sql = sql ? sql : "";

    return {
        .code = error.code,
        .extended_code = error.code,
        .message = std::move(error.message),
        .context = std::move(context),
    };
}

} // namespace sqlpp
