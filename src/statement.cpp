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
    Operation operation,
    ErrorContext context) const
{
    sqlite3* database = sqlite3_db_handle(statement_);
    const char* sql = sqlite3_sql(statement_);
    context.operation = operation;
    context.sql = sql ? sql : "";

    return {
        .kind = ErrorKind::sqlite_failure,
        .sqlite_code = code,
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
    return std::unexpected(
        make_error(result, Operation::step, std::move(context)));
}

Result<void>
Statement::reset(ErrorContext context)
{
    const int reset_result = sqlite3_reset(statement_);
    if (reset_result != SQLITE_OK)
    {
        return std::unexpected(
            make_error(reset_result, Operation::reset, std::move(context)));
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
            make_error(
                clear_result, Operation::clear_bindings, std::move(context)));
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
        context.operation = Operation::bind;
        context.sql = sql ? sql : "";
        return std::unexpected(Error{
            .kind = ErrorKind::unknown_parameter,
            .sqlite_code = std::nullopt,
            .message = "Unknown SQL parameter '" + parameter + "'",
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
    context.operation = Operation::bind;
    context.sql = sql ? sql : "";

    return std::unexpected(Error{
        .kind = ErrorKind::parameter_count_mismatch,
        .sqlite_code = std::nullopt,
        .message = "Expected " + std::to_string(expected) + " SQL " +
                   (expected == 1 ? "parameter" : "parameters") +
                   ", but received " + std::to_string(supplied),
        .context = std::move(context),
    });
}

Result<RowView>
Statement::current_row(ErrorContext context) const
{
    if (sqlite3_data_count(statement_) == 0)
    {
        const char* sql = sqlite3_sql(statement_);
        context.operation = Operation::read;
        context.sql = sql ? sql : "";
        return std::unexpected(Error{
            .kind = ErrorKind::no_current_row,
            .sqlite_code = std::nullopt,
            .message = "No current row is available; call step() and check "
                       "that it returned true",
            .context = std::move(context),
        });
    }

    return RowView{statement_};
}

Error
Statement::make_adapter_error(
    AdapterError error,
    Operation operation,
    int parameter,
    ErrorContext context) const
{
    context.parameter = parameter;
    if (error.kind == AdapterErrorKind::sqlite_failure)
    {
        return make_error(
            error.sqlite_code.value_or(SQLITE_ERROR),
            operation,
            std::move(context));
    }

    const char* sql = statement_ ? sqlite3_sql(statement_) : nullptr;
    context.operation = operation;
    context.sql = sql ? sql : "";

    return {
        .kind = ErrorKind::adapter_conversion,
        .sqlite_code = std::nullopt,
        .message = std::move(error.message),
        .context = std::move(context),
    };
}

} // namespace sqlpp
