#pragma once

#include <sqlpp/error.hpp>
#include <sqlpp/sqlite_adapter.hpp>

#include <sqlite3.h>

#include <string>

namespace sqlpp {

class RowView
{
public:
    template<readable T>
    [[nodiscard]]
    Result<std::remove_cvref_t<T>> get(int column) const
    {
        if (!statement_ || sqlite3_data_count(statement_) == 0)
        {
            return std::unexpected(
                make_error(SQLITE_MISUSE, "The row is no longer available"));
        }

        const int count = sqlite3_column_count(statement_);

        if (column < 0 || column >= count)
        {
            return std::unexpected(make_error(
                SQLITE_RANGE,
                "Column index: "
                    + std::to_string(column)
                    + " is outside the valid range"));
        }

        if (sqlite3_column_type(statement_, column) == SQLITE_NULL &&
            !is_optional_v<std::remove_cvref_t<T>>)
        {
            return std::unexpected(make_error(
                SQLITE_MISMATCH, "Cannot read SQL NULL into a "
                                 "non-nullable C++ type"
                                 "Use std::optional<T> for nullable columns."));
        }

        auto result = sqlite_adapter<std::remove_cvref_t<T>>::read(statement_, column);
        if (!result)
        {
            return std::unexpected(make_error(std::move(result.error()), column));
        }

        return std::move(*result);
    }

    template<typename T>
    requires (!readable<T>)
    [[nodiscard]]
    Result<std::remove_cvref_t<T>> get(int) const
    {
        static_assert(
            readable<T>,
            "Unsupported SQL result type. "
            "Provide a readable "
            "sqlpp::sqlite_adapter<T> specialization.");

        return {};
    }

private:
    friend class Statement;

    explicit RowView(sqlite3_stmt* statement) noexcept
        : statement_(statement){}


    [[nodiscard]]
    inline Error make_error(int code, std::string message) const
    {
        const char* sql = statement_ ? sqlite3_sql(statement_) : nullptr;

        return {
            .code = code,
            .extended_code = code,
            .message = message,
            .operation = "read",
            .sql = sql ? sql : "",
        };
    }

    [[nodiscard]]
    inline Error make_error(AdapterError error, int column) const
    {
        const char* sql = statement_ ? sqlite3_sql(statement_) : nullptr;

        if (error.source == AdapterErrorSource::sqlite)
        {
            sqlite3* database =
                statement_ ? sqlite3_db_handle(statement_) : nullptr;

            return {
                .code = error.code,
                .extended_code =
                    database ? sqlite3_extended_errcode(database) : error.code,
                .message = database ? sqlite3_errmsg(database)
                                    : sqlite3_errstr(error.code),
                .operation = "read",
                .sql = sql ? sql : "",
            };
        }

        return {
            .code = error.code,
            .extended_code = error.code,
            .message = std::move(error.message) + " at column " +
                       std::to_string(column),
            .operation = "read",
            .sql = sql ? sql : "",
        };
    }

    sqlite3_stmt* statement_{};
};


} // namespace sqlpp
