#include <sqlpp/database.hpp>

#include <sqlite3.h>

#include <expected>
#include <limits>
#include <string>
#include <utility>

namespace sqlpp
{
namespace
{

/**
 * @brief Builds an Error from an SQLite result and optional connection.
 * @param database SQLite Connection.
 * @param code Primary SQLite result code.
 * @param operation Operation that failed.
 * @param sql SQL associated with the failure, if any.
 * @return Error containing the available SQLite diagnostics.
 */
Error
sqlite_error(
    sqlite3* database,
    int code,
    Operation operation,
    ErrorContext context,
    std::string_view sql = {})
{
    context.operation = operation;
    context.sql = sql;
    return {
        .kind = ErrorKind::sqlite_failure,
        .sqlite_code = code,
        .message = database
            ? sqlite3_errmsg(database)
            : sqlite3_errstr(code),
        .context = std::move(context),
    };
}

} // namespace

Database::Database(Database&& other) noexcept
    : handle_(std::exchange(other.handle_, nullptr)) {}

Database&
Database::operator=(Database&& other) noexcept
{
    if (this != &other)
    {
        if (handle_)
        {
            sqlite3_close_v2(handle_);
        }
        handle_ = std::exchange(other.handle_, nullptr);
    }
    return *this;
}

Database::~Database()
{
    if (handle_)
    {
        sqlite3_close_v2(handle_);
    }
}

Result<Database>
Database::open(std::string_view path, ErrorContext context)
{
    sqlite3* handle = nullptr;
    const std::string null_terminated_path{path};
    const int result = sqlite3_open_v2(
        null_terminated_path.c_str(),
        &handle,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
        nullptr);

    if (result != SQLITE_OK)
    {
        Error error = sqlite_error(
            handle, result, Operation::open, std::move(context));
        if (handle)
        {
            sqlite3_close(handle);
        }
        return std::unexpected(std::move(error));
    }

    return Database{handle};
}

Result<void>
Database::execute(std::string_view sql, ErrorContext context)
{
    auto statement = prepare(sql, context);
    if (!statement)
    {
        return std::unexpected(std::move(statement.error()));
    }

    auto bound = statement->bind_all(context);
    if (!bound)
    {
        return std::unexpected(std::move(bound.error()));
    }

    return execute_prepared(*statement, sql, std::move(context));
}

Result<void>
Database::execute_prepared(
    Statement& statement,
    std::string_view sql,
    ErrorContext context)
{
    context.operation = Operation::execute;
    context.sql = sql;
    if (sqlite3_column_count(statement.statement_) != 0)
    {
        return std::unexpected(Error{
            .kind = ErrorKind::result_rows_not_allowed,
            .sqlite_code = std::nullopt,
            .message = "execute() cannot be used with a statement that "
                       "produces rows; use query()",
            .context = std::move(context),
        });
    }

    auto stepped = statement.step(context);
    if (!stepped)
    {
        return std::unexpected(std::move(stepped.error()));
    }

    if (*stepped)
    {
        return std::unexpected(Error{
            .kind = ErrorKind::result_rows_not_allowed,
            .sqlite_code = std::nullopt,
            .message = "execute() unexpectedly produced a row; use query()",
            .context = std::move(context),
        });
    }

    return {};
}

Result<Statement>
Database::prepare(std::string_view sql, ErrorContext context)
{
    context.operation = Operation::prepare;
    context.sql = sql;
    if (sql.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        return std::unexpected(Error{
            .kind = ErrorKind::sql_too_large,
            .sqlite_code = std::nullopt,
            .message = "SQL text is too large to prepare",
            .context = std::move(context),
        });
    }

    sqlite3_stmt* statement = nullptr;
    const char* tail = nullptr;

    const int result = sqlite3_prepare_v3(
        handle_,
        sql.data(),
        static_cast<int>(sql.size()),
        0,
        &statement,
        &tail);

    if (result != SQLITE_OK)
    {
        return std::unexpected(
            sqlite_error(
                handle_, result, Operation::prepare, std::move(context), sql));
    }

    if (!statement)
    {
        return std::unexpected(Error {
            .kind = ErrorKind::no_statement,
            .sqlite_code = std::nullopt,
            .message = "SQL contains no executable statement",
            .context = std::move(context),
        });
    }

    sqlite3_stmt* trailing_stmt = nullptr;
    const char* end = sql.data() + sql.size();

    const int trailing_result = sqlite3_prepare_v3(
        handle_,
        tail,
        static_cast<int>(end - tail),
        0,
        &trailing_stmt,
        nullptr);

    if (trailing_result != SQLITE_OK)
    {
        Error error = sqlite_error(
            handle_, trailing_result, Operation::prepare,
            std::move(context), sql);
        sqlite3_finalize(statement);
        return std::unexpected(std::move(error));
    }

    if (trailing_stmt)
    {
        sqlite3_finalize(trailing_stmt);
        sqlite3_finalize(statement);
        return std::unexpected(Error{
            .kind = ErrorKind::multiple_statements,
            .sqlite_code = std::nullopt,
            .message = "Expected exactly one SQL statement",
            .context = std::move(context),
        });
    }

    return Statement{statement};
}

} // namespace sqlpp
