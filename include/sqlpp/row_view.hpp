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
    Result<std::remove_cvref_t<T>> get(
        int column,
        ErrorContext context = {
            .location = std::source_location::current()}) const
    {
        context.operation = "read";
        context.column = column;
        const char* sql = statement_ ? sqlite3_sql(statement_) : nullptr;
        context.sql = sql ? sql : "";

        if (!statement_ || sqlite3_data_count(statement_) == 0)
        {
            return std::unexpected(
                make_error(SQLITE_MISUSE, "The row is no longer available",
                           std::move(context)));
        }

        const int count = sqlite3_column_count(statement_);

        if (column < 0 || column >= count)
        {
            return std::unexpected(make_error(
                SQLITE_RANGE,
                "Column index: "
                    + std::to_string(column)
                    + " is outside the valid range",
                std::move(context)));
        }

        if (sqlite3_column_type(statement_, column) == SQLITE_NULL &&
            !is_optional_v<std::remove_cvref_t<T>>)
        {
            return std::unexpected(make_error(
                SQLITE_MISMATCH, "Cannot read SQL NULL into a "
                                 "non-nullable C++ type. "
                                 "Use std::optional<T> for nullable columns.",
                std::move(context)));
        }

        auto result = sqlite_adapter<std::remove_cvref_t<T>>::read(statement_, column);
        if (!result)
        {
            return std::unexpected(
                make_error(std::move(result.error()), std::move(context)));
        }

        return std::move(*result);
    }

    template<typename T>
    requires (!readable<T>)
    [[nodiscard]]
    Result<std::remove_cvref_t<T>> get(
        int,
        ErrorContext = {
            .location = std::source_location::current()}) const
    {
        static_assert(
            readable<T>,
            "\n\n"
            "\n------- SQLPP Compilation Error: -------\n"
            "Unsupported SQL result type. "
            "Built-in readable types are bool, integral, floating-point, "
            "std::string, Blob, and std::optional<T>.\n"
            "Custom types require a readable "
            "sqlpp::sqlite_adapter<T> specialization.");

        return {};
    }

private:
    friend class Statement;

    explicit RowView(sqlite3_stmt* statement) noexcept
        : statement_(statement){}


    [[nodiscard]]
    inline Error make_error(
        int code,
        std::string message,
        ErrorContext context) const
    {
        return {
            .code = code,
            .extended_code = code,
            .message = std::move(message),
            .context = std::move(context),
        };
    }

    [[nodiscard]]
    inline Error make_error(
        AdapterError error,
        ErrorContext context) const
    {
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
                .context = std::move(context),
            };
        }

        return {
            .code = error.code,
            .extended_code = error.code,
            .message = std::move(error.message),
            .context = std::move(context),
        };
    }

    sqlite3_stmt* statement_{};
};


} // namespace sqlpp
