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

Result<void>
Statement::bind(std::string_view name, std::nullptr_t value)
{
    auto index = parameter_index(name);
    if (!index)
    {
        return std::unexpected(index.error());
    }

    return bind(*index, value);
}

Result<void>
Statement::bind(std::string_view name, std::int32_t value)
{
    auto index = parameter_index(name);
    if (!index)
    {
        return std::unexpected(index.error());
    }

    return bind(*index, value);
}

Result<void>
Statement::bind(std::string_view name, std::int64_t value)
{
    auto index = parameter_index(name);
    if (!index)
    {
        return std::unexpected(index.error());
    }

    return bind(*index, value);
}

Result<void>
Statement::bind(std::string_view name, double value)
{
    auto index = parameter_index(name);
    if (!index)
    {
        return std::unexpected(index.error());
    }

    return bind(*index, value);
}

Result<void>
Statement::bind(std::string_view name, std::string_view value)
{
    auto index = parameter_index(name);
    if (!index)
    {
        return std::unexpected(index.error());
    }

    return bind(*index, value);
}

Result<void>
Statement::bind(int index, std::nullptr_t)
{
    const int result = sqlite3_bind_null(statement_, index);

    if (result != SQLITE_OK)
    {
        return std::unexpected(make_error(result, "bind"));
    }

    return {};
}

Result<void>
Statement::bind(int index, std::int32_t value)
{
    const int result = sqlite3_bind_int(statement_, index, value);

    if (result != SQLITE_OK)
    {
        return std::unexpected(make_error(result, "bind"));
    }

    return {};
}

Result<void>
Statement::bind(int index, std::int64_t value)
{
    const int result = sqlite3_bind_int64(statement_, index, value);

    if (result != SQLITE_OK)
    {
        return std::unexpected(make_error(result, "bind"));
    }

    return {};
}

Result<void>
Statement::bind(int index, double value)
{
    const int result = sqlite3_bind_double(statement_, index, value);

    if (result != SQLITE_OK)
    {
        return std::unexpected(make_error(result, "bind"));
    }

    return {};
}

Result<void>
Statement::bind(int index, std::string_view value)
{
    const int result = sqlite3_bind_text(
        statement_,
        index,
        value.data(),
        static_cast<int>(value.size()),
        SQLITE_TRANSIENT);

    if (result != SQLITE_OK)
    {
        return std::unexpected(make_error(result, "bind"));
    }

    return {};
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

int
Statement::column_count() const noexcept
{
    return sqlite3_column_count(statement_);
}

bool
Statement::column_is_null(int index) const noexcept
{
    return sqlite3_column_type(statement_, index) == SQLITE_NULL;
}

std::int64_t
Statement::column_int64(int index) const noexcept
{
    return sqlite3_column_int64(statement_, index);
}

double
Statement::column_double(int index) const noexcept
{
    return sqlite3_column_double(statement_, index);
}

std::string_view
Statement::column_text(int index) const noexcept
{
    const auto* text = sqlite3_column_text(statement_, index);
    if (!text)
    {
        return {};
    }

    return {
        reinterpret_cast<const char*>(text),
        static_cast<std::size_t>(sqlite3_column_bytes(statement_, index)),
    };
}

std::string_view
Statement::column_name(int index) const noexcept
{
    const char* name = sqlite3_column_name(statement_, index);
    return name ? name : "";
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

} // namespace sqlpp
