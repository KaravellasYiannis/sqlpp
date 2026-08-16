#include <sqlpp/database.hpp>

#include <sqlite3.h>

#include <string>
#include <utility>

namespace sqlpp
{
namespace
{

/**
 * @brief Builds an Error from an SQLite result and optional connection.
 * @param database Connection that supplies extended diagnostics, if available.
 * @param code Primary SQLite result code.
 * @param operation Operation that failed.
 * @param sql SQL associated with the failure, if any.
 * @return Error containing the available SQLite diagnostics.
 */
Error
sqlite_error(sqlite3* database, int code, std::string_view operation, std::string_view sql = {})
{
    return {
        .code = code,
        .extended_code = database
            ? sqlite3_extended_errcode(database)
            : code,
        .message = database
            ? sqlite3_errmsg(database)
            : sqlite3_errstr(code),
        .operation = std::string{operation},
        .sql = std::string{sql}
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
Database::open(std::string_view path)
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
        Error error = sqlite_error(handle, result, "open");
        if (handle)
        {
            sqlite3_close(handle);
        }
        return std::unexpected(std::move(error));
    }

    return Database{handle};
}

Result<void>
Database::execute(std::string_view sql)
{
    char* error_message = nullptr;
    const std::string null_terminated_sql{sql};
    const int result = sqlite3_exec(handle_, null_terminated_sql.c_str(),
                                    nullptr, nullptr, &error_message);

    if (result != SQLITE_OK)
    {
        Error error = sqlite_error(handle_, result, "execute", sql);
        if (error_message)
        {
            error.message = error_message;
        }
        sqlite3_free(error_message);
        return std::unexpected(std::move(error));
    }

    return {};
}

Result<Statement>
Database::prepare(std::string_view sql)
{
    sqlite3_stmt* statement = nullptr;
    const int result = sqlite3_prepare_v3(
        handle_,
        sql.data(),
        static_cast<int>(sql.size()),
        0,
        &statement,
        nullptr);

    if (result != SQLITE_OK)
    {
        return std::unexpected(sqlite_error(handle_, result, "prepare", sql));
    }

    return Statement{statement};
}

} // namespace sqlpp
