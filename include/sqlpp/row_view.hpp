#pragma once

#include <sqlpp/error.hpp>
#include <sqlpp/sqlite_adapter.hpp>

#include <sqlite3.h>

#include <string>
#include <utility>

namespace sqlpp
{

/**
 * @brief Non-owning access to the current row of a prepared statement.
 *
 * A view is valid only until its statement is stepped, reset, moved from,
 * move-assigned, or destroyed. Using an invalidated view is a precondition
 * violation. Values returned by get<T>() are owned unless their adapter
 * explicitly documents otherwise.
 */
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
                "Column index "
                    + std::to_string(column)
                    + " is outside the valid range"));
        }

        if (sqlite3_column_type(statement_, column) == SQLITE_NULL &&
            !is_optional_v<std::remove_cvref_t<T>>)
        {
            return std::unexpected(make_error(
                SQLITE_MISMATCH, "Cannot read SQL NULL into a "
                                 "non-nullable C++ type. "
                                 "Use std::optional<T> for nullable columns."));
        }

        return sqlite_adapter<std::remove_cvref_t<T>>::read(statement_, column);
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
        : statement_(statement) {}

    [[nodiscard]]
    Error make_error(int code, std::string message) const
    {
        const char* sql = statement_ ? sqlite3_sql(statement_) : nullptr;

        return {
            .code = code,
            .extended_code = code,
            .message = std::move(message),
            .operation = "read",
            .sql = sql ? sql : "",
        };
    }

    sqlite3_stmt* statement_{};

};

} // namespace sqlpp
