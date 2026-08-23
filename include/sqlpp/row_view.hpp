#pragma once

#include <sqlpp/error.hpp>
#include <sqlpp/sqlite_adapter.hpp>

#include <sqlite3.h>

#include <string>

namespace sqlpp {

class RowView
{
public:
    template <readable T>
    [[nodiscard]]
    Result<std::remove_cvref_t<T>>
    get(int column, std::source_location location = std::source_location::current()) const
    {
        const char* sql = statement_ ? sqlite3_sql(statement_) : nullptr;
        sqlpp::ErrorContext context{
            .operation = Operation::read,
            .sql = sql ? sql : "",
            .location = location,
            .column = column,
        };

        if (!statement_ || sqlite3_data_count(statement_) == 0)
        {
            return std::unexpected(
                make_error(ErrorKind::no_current_row,
                           "The row is no longer available",
                           std::move(context)));
        }

        const int count = sqlite3_column_count(statement_);

        if (column < 0 || column >= count)
        {
            return std::unexpected(make_error(
                ErrorKind::column_out_of_range,
                "Column index " + std::to_string(column) +
                    " is out of range; valid indexes are [0, " +
                    std::to_string(count) + ")",
                std::move(context)));
        }

        if (sqlite3_column_type(statement_, column) == SQLITE_NULL &&
            !is_optional_v<std::remove_cvref_t<T>>)
        {
            return std::unexpected(make_error(
                ErrorKind::unexpected_null,
                "Cannot read SQL NULL into a non-nullable C++ type; use "
                "std::optional<T> for nullable columns",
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
        int, std::source_location = std::source_location::current()) const
    {
        static_assert(
            readable<T>,
            "sqlpp: unsupported result type; use a supported C++ type or "
            "provide sqlpp::sqlite_adapter<T>::read()");

        return {};
    }

private:
    friend class Statement;

    explicit RowView(sqlite3_stmt* statement) noexcept
        : statement_(statement){}


    [[nodiscard]]
    inline Error make_error(
        ErrorKind kind,
        std::string message,
        ErrorContext context) const
    {
        return {
            .kind = kind,
            .sqlite_code = std::nullopt,
            .message = std::move(message),
            .context = std::move(context),
        };
    }

    [[nodiscard]]
    inline Error make_error(
        AdapterError error,
        ErrorContext context) const
    {
        if (error.kind == AdapterErrorKind::sqlite_failure)
        {
            sqlite3* database =
                statement_ ? sqlite3_db_handle(statement_) : nullptr;
            const int code = error.sqlite_code.value_or(SQLITE_ERROR);

            return {
                .kind = ErrorKind::sqlite_failure,
                .sqlite_code = code,
                .message = database ? sqlite3_errmsg(database)
                                    : sqlite3_errstr(code),
                .context = std::move(context),
            };
        }

        return {
            .kind = ErrorKind::adapter_conversion,
            .sqlite_code = std::nullopt,
            .message = std::move(error.message),
            .context = std::move(context),
        };
    }

    sqlite3_stmt* statement_{};
};


} // namespace sqlpp
