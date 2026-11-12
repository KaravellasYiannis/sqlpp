#ifndef SQLPP_HPP
#define SQLPP_HPP

#if !defined(__cpp_impl_reflection)
#error "sqlpp requires C++26 reflection; use GCC 16+ with -std=c++26 -freflection"
#else

/**
 * @file sqlpp.hpp
 * @brief Header-only SQLite access with bound values and reflected owning rows.
 * @details Include this header and link SQLite. The library requires
 * GCC 16+ with -std=c++26 -freflection. See the usage and adapter guides.
 */

#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <limits>
#include <meta>
#include <optional>
#include <ostream>
#include <source_location>
#include <sqlite3.h>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

////////////////////////////////
//~ yk: Errors and diagnostic utilities

/** @brief SQLite ownership, typed values, eager queries, and structured errors. */
namespace sqlpp
{

/** @brief Operation being performed at the current context. */
enum class Operation
{
    unknown,        ///< No specific operation is recorded.
    open,           ///< Open a SQLite connection.
    prepare,        ///< Compile SQL into a prepared statement.
    bind,           ///< Bind a value to a parameter.
    execute,        ///< Run a statement without result rows.
    step,           ///< Advance prepared-statement execution.
    reset,          ///< Rewind a prepared statement.
    clear_bindings, ///< Replace bound values with NULL.
    read,           ///< Decode a column value.
    query,          ///< Prepare and bind a low-level statement.
    fetch,          ///< Fetch an owning collection of decoded rows.
    map,            ///< Match result columns to reflected fields.
};

/** @brief Classifies native SQLite and library validation failures. */
enum class ErrorKind
{
    sqlite_failure,           ///< SQLite reported a native failure.
    adapter_conversion,       ///< A value adapter rejected a conversion.
    unknown_parameter,        ///< A named parameter does not exist in the SQL.
    duplicate_parameter,      ///< The same named parameter was supplied more than once.
    parameter_count_mismatch, ///< Bound arguments do not cover the statement parameters.
    column_out_of_range,      ///< A zero-based column index is outside the result.
    no_current_row,           ///< No result row is currently available.
    unexpected_null,          ///< SQL NULL was read into a non-optional type.
    sql_too_large,            ///< SQL exceeds the supported SQLite text length.
    no_statement,             ///< SQL contains no executable statement.
    multiple_statements,      ///< SQL contains more than one executable statement.
    result_rows_not_allowed,  ///< execute() received a statement with result columns.
    result_rows_required,     ///< fetch() received a statement without result columns.
    missing_column,           ///< A reflected field has no matching result column.
    duplicate_column,         ///< A reflected field matches more than one result column.
};

/** @brief Diagnostic information for a failed SQLite or sqlpp operation. */
struct ErrorContext
{
    Operation operation{Operation::unknown}; ///< Failure phase; caller records the public entry point.
    std::string sql{};                       ///< SQL text associated with the failure, when available.
    std::source_location location{};         ///< Calling expression that initiated the operation.
    std::optional<int> column{};             ///< Zero-based column index, when available.
    std::optional<int> parameter{};          ///< One-based SQLite parameter index, when available.
    Operation caller{Operation::unknown};    ///< Public operation that initiated the failure.
    std::optional<std::size_t> row{};        ///< One-based result row, or attempted row for step failures.
    std::string row_type{};                  ///< Reflected result type, when available.
    std::string field{};                     ///< Reflected field name, when available.
    std::string cpp_type{};                  ///< C++ value type associated with the failure.
    std::string column_name{};               ///< SQLite result-column name, when available.
    std::string parameter_name{};            ///< SQL parameter name, when available.
};

/** @brief Diagnostic information for a failed SQLite or sqlpp operation. */
struct Error
{
    ErrorKind kind{};                 ///< Structured error classification.
    std::optional<int> sqlite_code{}; ///< Native SQLite result code; absent for library validation errors.
    std::string message{};            ///< Human-readable explanation of the failure.
    ErrorContext context{};           ///< SQL, source location, and available value context.

    /** @brief Formats all available diagnostic fields for display. */
    [[nodiscard]] std::string toString() const;
};

/** @brief Returns a display name for an operation. */
[[nodiscard]] std::string_view to_string(Operation operation) noexcept;
/** @brief Returns a display name for an error classification. */
[[nodiscard]] std::string_view to_string(ErrorKind kind) noexcept;

/** @brief Compatibility form of Error::toString(). */
[[nodiscard]] inline std::string format_error(const Error& error)
{
    return error.toString();
}

/** @brief Writes all available diagnostic fields to a stream. */
std::ostream& operator<<(std::ostream& stream, const Error& error);

/** @brief An owning value or a structured Error; void represents success only. */
template <typename T>
using Result = std::expected<T, Error>;

} // namespace sqlpp

/** @brief Formats an error using the standard string format specifications. */
template <>
struct std::formatter<sqlpp::Error> : std::formatter<std::string_view>
{
    /** @brief Writes the diagnostic text using the parsed string format specifications. */
    template <typename FormatContext>
    auto format(const sqlpp::Error& error, FormatContext& context) const
    {
        return std::formatter<std::string_view>::format(error.toString(), context);
    }
};

/** @brief Diagnostic type-name utilities. */
namespace sqlpp::utils
{
/** @brief Returns a reflected display name. */
template <typename T>
constexpr std::string_view
type_name()
{
    return std::meta::display_string_of(^^T);
}
} // namespace sqlpp::utils

////////////////////////////////
//~ yk: Type adapters and concepts

namespace sqlpp
{

/** @brief Identifies the kind of failure returned by an adapter. */
enum class AdapterErrorKind
{
    sqlite_failure,     ///< A SQLite binding or access operation failed.
    conversion_failure, ///< The C++ value or SQLite storage cannot be converted.
};

/** @brief Adapter failure before SQL and call-site context is attached. */
struct AdapterError
{
    AdapterErrorKind kind{};          ///< Whether SQLite failed or value conversion failed.
    std::optional<int> sqlite_code{}; ///< Native SQLite code for sqlite_failure; otherwise absent.
    std::string message{};            ///< Human-readable explanation of the failure.

    /** @brief Creates an adapter error from a native SQLite failure code. */
    static AdapterError sqlite_failure(int code)
    {
        return {
            .kind = AdapterErrorKind::sqlite_failure,
            .sqlite_code = code,
            .message = {},
        };
    }
    /** @brief Creates an adapter error explaining a rejected value conversion. */
    static AdapterError conversion_failure(std::string message)
    {
        return {
            .kind = AdapterErrorKind::conversion_failure,
            .sqlite_code = std::nullopt,
            .message = std::move(message),
        };
    }
};

/** @brief Adapter value or conversion/native failure, before public context is added. */
template <typename T>
using AdapterResult = std::expected<T, AdapterError>;

/** @brief Converts SQLITE_OK to success and any other code to an adapter error. */
inline AdapterResult<void> sqlite_result(int code) noexcept
{
    if (code == SQLITE_OK)
        return {};

    return std::unexpected(
        AdapterError::sqlite_failure(code));
}

namespace detail
{
inline std::string_view
storage_name(int type)
{
    switch (type)
    {
    case SQLITE_INTEGER:
        return "INTEGER";
    case SQLITE_FLOAT:
        return "REAL";
    case SQLITE_TEXT:
        return "TEXT";
    case SQLITE_BLOB:
        return "BLOB";
    default:
        return "NULL";
    }
}

inline AdapterResult<void>
require_storage(sqlite3_stmt* statement, int column, int expected)
{
    const int actual = sqlite3_column_type(statement, column);
    if (actual == expected || (expected == SQLITE_FLOAT && actual == SQLITE_INTEGER))
    {
        return {};
    }
    return std::unexpected(AdapterError::conversion_failure(
        std::format("Expected SQLite {}, got {}", storage_name(expected), storage_name(actual))));
}
} // namespace detail

/**
 * @brief Customization point for binding and reading C++ values.
 *
 * A specialization may provide bind(), read(), or both. The bindable and
 * readable concepts expose only operations supplied by the specialization.
 * bind(sqlite3_stmt*, int, value) must return AdapterResult<void> and receives
 * a one-based parameter index. read(sqlite3_stmt*, int) must return
 * AdapterResult<T> and receives a zero-based column index on the current row.
 * Readers are responsible for returned-value lifetimes. See the adapter guide.
 */
template <typename T>
struct sqlite_adapter;

/** @brief Built-in value adapter for std::nullptr_t. */
template<>
struct sqlite_adapter<std::nullptr_t>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, std::nullptr_t) noexcept
    {
        return sqlite_result(sqlite3_bind_null(statement, index));
    }
};

/** @brief INTEGER adapter with signed SQLite binding and checked C++ decoding ranges. */
template <std::integral T>
    requires(!std::same_as<T, bool> && sizeof(T) <= sizeof(std::int64_t))
struct sqlite_adapter<T>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, T value)
    {
        if constexpr (std::is_unsigned_v<T>)
        {
            if (static_cast<std::uint64_t>(value) >
                static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
            {
                return std::unexpected(AdapterError::conversion_failure(
                    std::format("Integer value {} cannot be represented as SQLite INTEGER",
                                static_cast<std::uint64_t>(value))));
            }
        }

        return sqlite_result(sqlite3_bind_int64(
            statement, index, static_cast<std::int64_t>(value)));
    }

    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<T> read(sqlite3_stmt* statement, int column)
    {
        auto storage = detail::require_storage(statement, column, SQLITE_INTEGER);
        if (!storage) return std::unexpected(std::move(storage.error()));
        const std::int64_t value = sqlite3_column_int64(statement, column);
        const bool fits = [&]
        {
            if constexpr (std::is_signed_v<T>)
                return value >= static_cast<std::int64_t>(std::numeric_limits<T>::lowest()) &&
                       value <= static_cast<std::int64_t>(std::numeric_limits<T>::max());
            else
                return value >= 0 && static_cast<std::uint64_t>(value) <=
                                         static_cast<std::uint64_t>(std::numeric_limits<T>::max());
        }();
        if (!fits)
        {
            return std::unexpected(AdapterError::conversion_failure(
                std::format(
                    "Integer value {} cannot be represented as {}",
                    value,
                    sqlpp::utils::type_name<T>())));
        }

        return static_cast<T>(value);
    }
};

/** @brief REAL adapter accepting INTEGER or REAL on read, with checked finite ranges. */
template <std::floating_point T>
struct sqlite_adapter<T>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, T value)
    {
        if (std::isfinite(value) && (value < -std::numeric_limits<double>::max() ||
                                     value > std::numeric_limits<double>::max()))
        {
            return std::unexpected(AdapterError::conversion_failure(
                "Floating-point value cannot be represented as SQLite REAL"));
        }
        return sqlite_result(sqlite3_bind_double(statement, index, static_cast<double>(value)));
    }

    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<T> read(sqlite3_stmt* statement, int column)
    {
        auto storage = detail::require_storage(statement, column, SQLITE_FLOAT);
        if (!storage) return std::unexpected(std::move(storage.error()));
        const double value = sqlite3_column_double(statement, column);
        if (std::isfinite(value))
        {
            const auto extended = static_cast<long double>(value);
            const auto minimum = static_cast<long double>(std::numeric_limits<T>::lowest());
            const auto maximum = static_cast<long double>(std::numeric_limits<T>::max());

            if (extended < minimum || extended > maximum)
            {
                return std::unexpected(AdapterError::conversion_failure(
                    std::format(
                        "Floating-point value {} cannot be represented as {}",
                        value,
                        sqlpp::utils::type_name<T>())));
            }
        }

        return static_cast<T>(value);
    }
};

/** @brief Built-in value adapter for std::string_view. */
template<>
struct sqlite_adapter<std::string_view>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, std::string_view value)
    {
        const char* data = value.empty() ? "" : value.data();

        return sqlite_result(sqlite3_bind_text64(
            statement, index, data, static_cast<sqlite3_uint64>(value.size()),
            SQLITE_TRANSIENT, SQLITE_UTF8));
    }
};

/** @brief Built-in value adapter for bool. */
template<>
struct sqlite_adapter<bool>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, bool value) noexcept
    {
        return sqlite_result(sqlite3_bind_int(statement, index, value ? 1 : 0));
    }

    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<bool> read(sqlite3_stmt* statement, int column)
    {
        auto storage = detail::require_storage(statement, column, SQLITE_INTEGER);
        if (!storage) return std::unexpected(std::move(storage.error()));
        return sqlite3_column_int64(statement, column) != 0;
    }
};

/** @brief Built-in value adapter for std::string. */
template<>
struct sqlite_adapter<std::string>
{
    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<std::string> read(sqlite3_stmt* statement, int column)
    {
        auto storage = detail::require_storage(statement, column, SQLITE_TEXT);
        if (!storage) return std::unexpected(std::move(storage.error()));
        const auto* text = sqlite3_column_text(statement, column);
        if (!text)
        {
            sqlite3* database = sqlite3_db_handle(statement);

            if (database && sqlite3_errcode(database) == SQLITE_NOMEM)
            {
                return std::unexpected(AdapterError::sqlite_failure(SQLITE_NOMEM));
            }

            return std::string{};
        }

        const int size = sqlite3_column_bytes(statement, column);
        return std::string{
            reinterpret_cast<const char*>(text),
            static_cast<std::size_t>(size),
        };
    }
};

/** @brief Owned sequence of bytes used for SQLite BLOB values. */
using Blob = std::vector<std::byte>;

/** @brief Built-in value adapter for Blob. */
template<>
struct sqlite_adapter<Blob>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, const Blob& value) noexcept
    {
        // SQLite interprets a null pointer as SQL NULL regardless of size.
        static constexpr std::byte empty{};

        const void* data = value.empty()
            ? static_cast<const void*>(&empty)
            : static_cast<const void*>(value.data());

        return sqlite_result(sqlite3_bind_blob64(
            statement, index, data, static_cast<sqlite3_uint64>(value.size()),
            SQLITE_TRANSIENT));
    }

    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<Blob> read(sqlite3_stmt* statement, int column)
    {
        auto storage = detail::require_storage(statement, column, SQLITE_BLOB);
        if (!storage) return std::unexpected(std::move(storage.error()));
        const int size = sqlite3_column_bytes(statement, column);
        if (size == 0)
        {
            return Blob{};
        }

        const void* data = sqlite3_column_blob(statement, column);
        if (!data)
        {
            sqlite3* database = sqlite3_db_handle(statement);
            const int code = database ? sqlite3_errcode(database) : SQLITE_NOMEM;
            return std::unexpected(AdapterError::sqlite_failure(code));
        }

        const auto* first = static_cast<const std::byte*>(data);
        return Blob{first, first + static_cast<std::size_t>(size)};
    }
};

/** @brief Removes reference and cv qualifiers from an argument type. */
template<typename T>
using raw_value_t = std::remove_cvref_t<T>;

/** @brief Whether T is a character array accepted as text input. */
template<typename T>
inline constexpr bool is_character_array_v =
    std::is_array_v<std::remove_reference_t<T>>
    && std::same_as<
        std::remove_cv_t<
            std::remove_extent_t<std::remove_reference_t<T>>>,
        char>;

/** @brief Text inputs normalized to std::string_view for binding. */
template<typename T>
concept text_bindable =
    std::same_as<raw_value_t<T>, std::string>
    || std::same_as<raw_value_t<T>, std::string_view>
    || is_character_array_v<T>;

/** @brief Adapter lookup type; normalizes text inputs to std::string_view. */
template <typename T>
using adapter_value_t = std::conditional_t<text_bindable<T>, std::string_view, raw_value_t<T>>;

/** @brief T has an adapter bind operation returning exactly AdapterResult<void>. */
template<typename T>
concept bindable = requires(sqlite3_stmt* statement, int index, T&& value)
{
    {
        sqlite_adapter<adapter_value_t<T>>::bind(statement, index, std::forward<T>(value))
    } -> std::same_as<AdapterResult<void>>;
};

/** @brief T has an adapter read operation returning exactly AdapterResult<T>. */
template <typename T>
concept readable = requires(sqlite3_stmt* statement, int column)
{
    {
        sqlite_adapter<std::remove_cvref_t<T>>::read(statement, column)
    } -> std::same_as<AdapterResult<std::remove_cvref_t<T>>>;
};

namespace detail
{
// Plain text keeps the diagnostic visible in terminals, IDEs, and captured build logs.
consteval std::string
compile_error(std::string_view message)
{
    std::string text = "\n\n==================== SQLPP ERROR ====================\n";
    const auto fix = message.find("; ");
    text += message.substr(0, fix);
    if (fix != std::string_view::npos)
    {
        text += "\n\nFix: ";
        text += message.substr(fix + 2);
    }
    text += "\n=====================================================\n";
    return text;
}

template <typename T, std::size_t Index = 0>
consteval bool
check_binding_type()
{
    constexpr bool valid = bindable<T>;
    if constexpr (!valid)
    {
        constexpr auto message = []
        {
            std::string text = "sqlpp: unsupported binding type '";
            text += utils::type_name<raw_value_t<T>>();
            text += "'";
            if constexpr (Index != 0)
            {
                text += " for argument ";
                std::string digits;
                for (auto n = Index; n != 0; n /= 10)
                    digits += char('0' + n % 10);
                for (auto i = digits.size(); i != 0; --i)
                    text += digits[i - 1];
            }
            if constexpr (std::same_as<raw_value_t<T>, const char*> ||
                          std::same_as<raw_value_t<T>, char*>)
                text += "; use std::string_view{text} or std::string{text}";
            else if constexpr (requires(sqlite3_stmt* stmt, T&& value) {
                                   sqlite_adapter<adapter_value_t<T>>::bind(
                                       stmt, 1, std::forward<T>(value));
                               })
                text += "; sqlite_adapter<T>::bind() must return sqlpp::AdapterResult<void>";
            else
                text += "; use a supported C++ type or provide "
                        "sqlpp::sqlite_adapter<T>::bind(sqlite3_stmt*, int, value) returning "
                        "sqlpp::AdapterResult<void>";
            return compile_error(text);
        };
        static_assert(valid, message());
    }
    return valid;
}

template <typename T>
consteval std::string
read_type_message(std::string_view field = {}, std::string_view row = {})
{
    std::string text = "sqlpp: unsupported result type";
    if (!field.empty()) text += " for field '" + std::string(field) + "'";
    if (!row.empty()) text += " in '" + std::string(row) + "'";
    text += ": '" + std::string(utils::type_name<T>()) + "'";
    if constexpr (requires(sqlite3_stmt* stmt) {
                      sqlite_adapter<std::remove_cvref_t<T>>::read(stmt, 0);
                  })
        text += "; sqlite_adapter<T>::read() must return sqlpp::AdapterResult<T>";
    else
        text += "; provide sqlpp::sqlite_adapter<T>::read(sqlite3_stmt*, int) returning "
                "sqlpp::AdapterResult<T>";
    return compile_error(text);
}
} // namespace detail

/** @brief Whether a type is a std::optional specialization. */
template <typename T>
inline constexpr bool is_optional_v = false;

/** @brief Recognizes nullable std::optional values. */
template <typename T>
inline constexpr bool is_optional_v<std::optional<T>> = true;

/** @brief Built-in value adapter for std::optional<T>. */
template <typename T>
struct sqlite_adapter<std::optional<T>>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, const std::optional<T>& value)
    requires bindable<const T&>
    {
        if (!value)
        {
            return sqlite_result(sqlite3_bind_null(statement, index));
        }

        using value_type = adapter_value_t<const T&>;

        return sqlite_adapter<value_type>::bind(statement, index, *value);
    }

    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<std::optional<T>> read(sqlite3_stmt* statement, int column)
    requires readable<T>
    {
        if (sqlite3_column_type(statement, column) == SQLITE_NULL)
        {
            return std::nullopt;
        }
        return sqlite_adapter<T>::read(statement, column);
    }
};

/** @brief Built-in value adapter for std::nullopt_t. */
template<>
struct sqlite_adapter<std::nullopt_t>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, std::nullopt_t) noexcept
    {
        return sqlite_result(sqlite3_bind_null(statement, index));
    }
};

} // namespace sqlpp

////////////////////////////////
//~ yk: Row views

namespace sqlpp {

/**
 * @brief Borrowed access to a prepared statement's current row.
 * @warning Do not use a view after its statement steps, resets, moves, is
 * assigned, or is destroyed. A view does not extend the statement's lifetime.
 */
class RowView
{
public:
    /**
     * @brief Decodes one current-row column through its value adapter.
     * @tparam T Readable C++ value type; use std::optional<T> for nullable columns.
     * @param column Zero-based column index.
     * @param location Call site to attach to failures.
     * @return The decoded value, or a state, index, NULL, storage, or conversion error.
     * Built-in strings and blobs own their data. Custom adapters control ownership.
     */
    template <readable T>
    [[nodiscard]]
    Result<std::remove_cvref_t<T>>
    get(int column, std::source_location location = std::source_location::current()) const
    {
        auto context = [&]
        {
            const char* sql = statement_ ? sqlite3_sql(statement_) : nullptr;
            const char* name =
                statement_ && column >= 0 && column < sqlite3_column_count(statement_)
                    ? sqlite3_column_name(statement_, column)
                    : nullptr;
            return ErrorContext{
                .operation = Operation::read,
                .sql = sql ? sql : "",
                .location = location,
                .column = column,
                .cpp_type = std::string(utils::type_name<std::remove_cvref_t<T>>()),
                .column_name = name ? name : "",
            };
        };

        if (!statement_ || sqlite3_data_count(statement_) == 0)
        {
            return std::unexpected(
                make_error(ErrorKind::no_current_row, "The row is no longer available", context()));
        }

        const int count = sqlite3_column_count(statement_);

        if (column < 0 || column >= count)
        {
            return std::unexpected(make_error(ErrorKind::column_out_of_range,
                                              "Column index " + std::to_string(column) +
                                                  " is out of range; valid indexes are [0, " +
                                                  std::to_string(count) + ")",
                                              context()));
        }

        if (sqlite3_column_type(statement_, column) == SQLITE_NULL &&
            !is_optional_v<std::remove_cvref_t<T>>)
        {
            return std::unexpected(
                make_error(ErrorKind::unexpected_null,
                           "Cannot read SQL NULL into a non-nullable C++ type; use "
                           "std::optional<T> for nullable columns",
                           context()));
        }

        auto result = sqlite_adapter<std::remove_cvref_t<T>>::read(statement_, column);
        if (!result)
        {
            return std::unexpected(make_error(std::move(result.error()), context()));
        }

        return std::move(*result);
    }

    /** @brief Produces a focused diagnostic for unsupported result types. */
    template<typename T>
    requires (!readable<T>)
    [[nodiscard]]
    Result<std::remove_cvref_t<T>> get(
        int, std::source_location = std::source_location::current()) const
    {
        constexpr bool valid = readable<T>;
        static_assert(valid, detail::read_type_message<T>());

        return std::unexpected(Error{});
    }

private:
    friend class Statement;
    friend class Database;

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

////////////////////////////////
//~ yk: Reflected row mapping

namespace sqlpp::detail
{
template <typename T>
consteval bool
check_row_type()
{
    if constexpr (!std::is_class_v<T> || !std::is_aggregate_v<T>)
    {
        static_assert(std::is_class_v<T> && std::is_aggregate_v<T>,
                      compile_error("sqlpp: fetch<T> requires a public aggregate struct"));
        return false;
    }
    else if constexpr (!std::meta::bases_of(^^T, std::meta::access_context::unprivileged()).empty())
    {
        static_assert(std::meta::bases_of(^^T, std::meta::access_context::unprivileged()).empty(),
                      compile_error("sqlpp: fetched structs must not have base classes"));
        return false;
    }
    else
    {
        static constexpr auto members = std::define_static_array(
            std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unprivileged()));
        static_assert(!members.empty(),
                      compile_error("sqlpp: fetched structs must have at least one field"));
        constexpr bool fields_valid = []
        {
            bool valid = !members.empty();
            template for (constexpr auto member : members)
            {
                using Field = [:std::meta::type_of(member):];
                constexpr bool writable = !std::is_reference_v<Field> &&
                                          std::is_assignable_v<Field&, Field> &&
                                          !std::meta::is_bit_field(member);
                constexpr auto name = std::meta::identifier_of(member);
                if constexpr (std::is_reference_v<Field>)
                    static_assert(!std::is_reference_v<Field>,
                                  compile_error(std::string{"sqlpp: field '"} + std::string(name) +
                                                "' must not be a reference"));
                else if constexpr (std::meta::is_bit_field(member))
                    static_assert(!std::meta::is_bit_field(member),
                                  compile_error(std::string{"sqlpp: field '"} + std::string(name) +
                                                "' must not be a bit-field"));
                else if constexpr (!writable)
                    static_assert(writable,
                                  compile_error(std::string{"sqlpp: field '"} + std::string(name) +
                                                "' must be writable"));
                else
                {
                    constexpr bool can_read = readable<Field>;
                    static_assert(can_read, read_type_message<Field>(name, utils::type_name<T>()));
                }
                valid = valid && writable && readable<Field>;
            }
            return valid;
        }();
        if constexpr (fields_valid)
            static_assert(std::is_default_constructible_v<T>,
                          compile_error("sqlpp: fetched structs must be default constructible"));
        return fields_valid && std::is_default_constructible_v<T>;
    }
}

inline Result<int>
find_column(sqlite3_stmt* statement, std::string_view field, ErrorContext context)
{
    auto failure = [&](ErrorKind kind, std::string message) -> Result<int>
    {
        context.operation = Operation::map;
        context.sql = sqlite3_sql(statement);
        context.field = field;
        return std::unexpected(Error{
            .kind = kind,
            .message = std::move(message),
            .context = std::move(context),
        });
    };
    int found = -1;
    for (int column = 0; column < sqlite3_column_count(statement); ++column)
    {
        const char* name = sqlite3_column_name(statement, column);
        if (name && field == name)
        {
            if (found != -1)
                return failure(ErrorKind::duplicate_column,
                               std::format("Result columns at indexes {} and {} (zero-based) both "
                                           "match field '{}'; use distinct SQL aliases",
                                           found,
                                           column,
                                           field));
            found = column;
        }
    }
    if (found == -1)
    {
        std::string names;
        for (int column = 0; column < sqlite3_column_count(statement); ++column)
        {
            if (column != 0) names += ", ";
            const char* name = sqlite3_column_name(statement, column);
            names += "\"" + std::string(name ? name : "") + "\"";
        }
        return failure(
            ErrorKind::missing_column,
            "No result column matches field '" + std::string(field) +
                "'. Returned columns: " + names +
                ". Column matching is case-sensitive; use an SQL alias to match the field name");
    }
    return found;
}
} // namespace sqlpp::detail

////////////////////////////////
//~ yk: Prepared statements and named arguments

namespace sqlpp
{

/** @brief Non-owning association between a parameter name and bound value. */
template <typename T>
struct NamedArg
{
    std::string_view name; ///< Borrowed SQL parameter name.
    const T& value;        ///< Borrowed bound value; it must outlive binding.
};

/**
 * @brief Creates a named argument for binding to a prepared statement.
 * @tparam T Bound value type.
 * @param name SQL parameter name, with or without a supported prefix.
 * @param value Value to bind.
 * @return A non-owning named argument.
 */
template <typename T>
NamedArg<T> arg(std::string_view name, const T& value)
{
    return {name, value};
}

/** @brief Creates a borrowed named argument using the variable spelling as its name. */
#define SQLPP_ARG(x) ::sqlpp::arg(#x, x)

/** @brief Whether a type is a NamedArg specialization. */
template <typename T>
inline constexpr bool is_named_argument_v = false;

/** @brief Recognizes a named argument wrapper. */
template <typename T>
inline constexpr bool is_named_argument_v<NamedArg<T>> = true;

/** @brief A NamedArg after removing reference and cv qualifiers. */
template <typename T>
concept named_argument = is_named_argument_v<std::remove_cvref_t<T>>;

namespace detail
{
template <std::size_t Index, typename T>
consteval bool
check_argument()
{
    if constexpr (named_argument<T>)
        return check_binding_type<decltype(std::declval<T>().value), Index>();
    else return check_binding_type<T, Index>();
}

template <typename... Args>
consteval bool
check_arguments()
{
    constexpr bool mixed = (named_argument<Args> || ...) && !(named_argument<Args> && ...);
    static_assert(
        !mixed,
        compile_error(
            "sqlpp: Cannot mix positional values and sqlpp::arg() named arguments in one call"));
    if constexpr (mixed) return false;
    else
        return []<std::size_t... I>(std::index_sequence<I...>)
        {
            return (check_argument<I + 1, Args>() & ... & true);
        }(std::index_sequence_for<Args...>{});
}

inline Error
with_caller(Error error, Operation caller, std::string_view row_type = {})
{
    error.context.caller = caller;
    error.context.row_type = row_type;
    return error;
}
} // namespace detail

/**
 * @brief Unique owner of a prepared SQLite statement.
 * @details May outlive its Database wrapper: SQLite defers closing the connection
 * until outstanding statements are finalized. Obtain one via prepare() or query().
 */
class Statement
{
public:
    /** @brief Prepared statements cannot be copied. */
    Statement(const Statement&) = delete;

    /** @brief Prepared statements cannot be copy-assigned. */
    Statement& operator=(const Statement&) = delete;

    /**
     * @brief Transfers ownership of a prepared SQLite statement.
     * @param other Statement to move from; it is left without a handle.
     */
    Statement(Statement&& other) noexcept;

    /**
     * @brief Replaces this statement with one owned by another object.
     * @param other Statement to move from; it is left without a handle.
     * @return This object.
     */
    Statement& operator=(Statement&& other) noexcept;

    /** @brief Finalizes the owned SQLite statement. */
    ~Statement();
    /**
     * @brief Binds a supported C++ value to a one-based parameter index.
     * @param index Parameter index.
     * @param value Value to bind.
     * @param context Diagnostic context; defaults to the calling location.
     * @return Success, or details of an unknown parameter or SQLite bind error.
     */
    template <bindable T>
    [[nodiscard]]
    Result<void> bind(
        int index,
        T&& value,
        ErrorContext context = {
            .location = std::source_location::current()})
    {
        using value_type = adapter_value_t<T>;
        auto result = sqlite_adapter<value_type>::bind(statement_, index, std::forward<T>(value));
        if (!result)
        {
            context.cpp_type = utils::type_name<raw_value_t<T>>();
            return std::unexpected(
                make_adapter_error(
                    std::move(result.error()), Operation::bind, index,
                    std::move(context)));
        }

        return {};
    }

    /**
     * @brief Produces a focused diagnostic for unsupported indexed values.
     */
    template<typename T>
    requires (!bindable<T>)
    [[nodiscard]]
    Result<void> bind(
        int,
        T&&,
        ErrorContext = {
            .location = std::source_location::current()})
    {
        detail::check_binding_type<T>();

        return {};
    }

    /**
     * @brief Produces a focused diagnostic for unsupported named values.
     */
    template<typename T>
    requires (!bindable<T>)
    [[nodiscard]]
    Result<void> bind(
        std::string_view,
        T&&,
        ErrorContext = {
            .location = std::source_location::current()})
    {
        detail::check_binding_type<T>();

        return {};
    }

    /**
     * @brief Binds a value by SQL parameter name.
     * @param name Name with or without a colon, at-sign, or dollar prefix.
     * @param value Value copied or converted by the selected adapter.
     * @param context Diagnostic context; defaults to the calling location.
     * @return Success, or an unknown-parameter, SQLite, or conversion error.
     */
    template <bindable T>
    [[nodiscard]]
    Result<void> bind(
        std::string_view name,
        T&& value,
        ErrorContext context = {
            .location = std::source_location::current()})
    {
        auto index = parameter_index(name, context);
        if (!index)
        {
            return std::unexpected(std::move(index.error()));
        }
        return bind(*index, std::forward<T>(value), std::move(context));
    }

    /**
     * @brief Returns the number of bind parameters in the statement.
     * @return SQLite bind parameter count.
     */
    [[nodiscard]] int parameter_count() const noexcept;

    /**
     * @brief Binds a NamedArg using the matching typed bind overload.
     * @tparam T Bound value type.
     * @param argument Parameter name and value to bind.
     * @param context Diagnostic context; defaults to the calling location.
     * @return Success, or details of the bind error.
     */
    template <typename T>
    [[nodiscard]] Result<void> bind(
        const NamedArg<T>& argument,
        ErrorContext context = {
            .location = std::source_location::current()})
    {
        return bind(argument.name, argument.value, std::move(context));
    }

    /**
     * @brief Advances the statement to its next result.
     * @return `true` when a row is available, `false` when execution has
     * completed, or details of the SQLite step error.
     */
    [[nodiscard]] Result<bool> step(
        ErrorContext context = {
            .location = std::source_location::current()});

    /**
     * @brief Returns a borrowed view of the current result row.
     *
     * A row is available only after step() returns true. The view is
     * invalidated by another step(), reset(), move, assignment, or destruction.
     * Invalidated views must not be used.
     *
     * @return A borrowed row view, or an error when no row is available.
     */
    [[nodiscard]] Result<RowView> current_row(
        ErrorContext context = {
            .location = std::source_location::current()}) const;

    /**
     * @brief Rewinds the statement while preserving existing bindings.
     * @return Success, or details of the SQLite reset error.
     */
    [[nodiscard]] Result<void> reset(
        ErrorContext context = {
            .location = std::source_location::current()});

    /**
     * @brief Replaces every bound parameter value with SQL NULL.
     * @return Success, or details of the SQLite clear-bindings error.
     */
    [[nodiscard]] Result<void> clear_bindings(
        ErrorContext context = {
            .location = std::source_location::current()});

    /**
     * @brief Returns the underlying prepared-statement handle.
     * @return A borrowed handle valid until this object is destroyed, moved
     * from, or move-assigned.
     */
    [[nodiscard]] sqlite3_stmt* native_handle() noexcept
    {
        return statement_;
    }

private:
    friend class Database;

    /**
     * @brief Takes ownership of an existing prepared-statement handle.
     * @param statement Non-null handle to own.
     */
    explicit Statement(sqlite3_stmt* statement) noexcept : statement_(statement) {}

    /**
     * @brief Builds an Error from the statement's associated connection.
     * @param code Primary SQLite result code.
     * @param operation Operation that failed.
     * @return Error containing SQLite diagnostics and statement SQL.
     */
    [[nodiscard]] Error make_error(
        int code,
        Operation operation,
        ErrorContext context) const;

    /**
     * @brief Resolves a named SQL parameter to its one-based SQLite index.
     * @param name Parameter name, with or without `:`, `@`, or `$` prefix.
     * @return Parameter index, or an SQLITE_RANGE error when it is unknown.
     */
    [[nodiscard]] Result<int> parameter_index(
        std::string_view name,
        ErrorContext context) const;

    /**
     * @brief Binds indexed arguments in order and stops after the first error.
     * @tparam Args Positional argument types.
     * @param args Arguments to bind.
     * @return Success, or details of the first bind error.
     */
    template <typename... Args>
    [[nodiscard]]
    Result<void> bind_positional_all(
        ErrorContext context,
        Args&&... args)
    {
        auto count_result = validate_parameter_count(sizeof...(Args), context);

        if (!count_result)
        {
            return count_result;
        }

        Result<void> result{};
        int index = 1;

        auto bind_one = [&](auto&& value)
        {
            if (result)
            {
                result = bind(
                    index, std::forward<decltype(value)>(value), context);
            }

            ++index;
        };

        (bind_one(std::forward<Args>(args)), ...);

        return result;
    }

    /**
     * @brief Binds named arguments in order and stops after the first error.
     * @tparam Args Named argument types.
     * @param args Arguments to bind.
     * @return Success, or details of the first bind error.
     */
    template <typename... Args>
    [[nodiscard]]
    Result<void> bind_named_all(
        ErrorContext context,
        Args&&... args)
    {
        auto count_result = validate_parameter_count(sizeof...(Args), context);

        if (!count_result)
        {
            return count_result;
        }

        Result<void> result{};
        std::array<int, sizeof...(Args)> indexes{};
        std::size_t used = 0;
        auto bind_one = [&](const auto& argument)
        {
            if (!result) return;
            auto index = parameter_index(argument.name, context);
            if (!index)
            {
                result = std::unexpected(std::move(index.error()));
                return;
            }
            for (std::size_t i = 0; i < used; ++i)
            {
                if (indexes[i] == *index)
                {
                    context.operation = Operation::bind;
                    context.sql = sqlite3_sql(statement_);
                    context.parameter = *index;
                    context.parameter_name = argument.name;
                    result = std::unexpected(Error{
                        .kind = ErrorKind::duplicate_parameter,
                        .message = "SQL parameter '" + std::string(argument.name) +
                                   "' was supplied more than once",
                        .context = context,
                    });
                    return;
                }
            }
            indexes[used++] = *index;
            result = bind(*index, argument.value, context);
        };

        (bind_one(std::forward<Args>(args)),...);

        return result;
    }

    template <typename... Args>
    [[nodiscard]]
    Result<void> bind_all(ErrorContext context, Args&&... args)
    {
        if constexpr (sizeof...(Args) == 0)
        {
            return validate_parameter_count(0, std::move(context));
        }
        else if constexpr ((named_argument<Args> && ...))
        {
            return bind_named_all(
                std::move(context), std::forward<Args>(args)...);
        }
        else if constexpr ((named_argument<Args> || ...))
        {
            static_assert((named_argument<Args> && ...),
                           "Cannot mix positional values and sqlpp::arg() named "
                           "arguments in one call");

            return {};
        }
        else
        {
            return bind_positional_all(
                std::move(context), std::forward<Args>(args)...);
        }
    }

    [[nodiscard]] Result<void> validate_parameter_count(
        std::size_t supplied,
        ErrorContext context) const;
    [[nodiscard]] Error make_adapter_error(
        AdapterError error,
        Operation operation,
        int parameter,
        ErrorContext context) const;

    sqlite3_stmt* statement_{};
};

} // namespace sqlpp

////////////////////////////////
//~ yk: Database connections

namespace sqlpp
{

/** @brief SQL text paired with the source location of the calling expression. */
struct Sql
{
    std::string_view text;         ///< Borrowed SQL text; it must outlive the operation.
    std::source_location location; ///< Source location captured when constructing the SQL argument.

    /**
     * @brief Borrows SQL text and captures the caller's source location.
     * @param value Text convertible to std::string_view; not copied here.
     * @param source Location of the calling expression.
     */
    template<typename T>
    requires std::constructible_from<std::string_view, T&&>
    Sql(
        T&& value,
        std::source_location source = std::source_location::current())
        : text(std::forward<T>(value)), location(source)
    {
    }
};

/** @brief Unique owner of an SQLite database connection. */
class Database
{
public:
    /** @brief Database connections cannot be copied. */
    Database(const Database&) = delete;

    /** @brief Database connections cannot be copy-assigned. */
    Database& operator=(const Database&) = delete;

    /**
     * @brief Transfers ownership of an open SQLite connection.
     * @param other Connection to move from; it is left without a handle.
     */
    Database(Database&& other) noexcept;

    /**
     * @brief Replaces this connection with one owned by another object.
     * @param other Connection to move from; it is left without a handle.
     * @return This object.
     */
    Database& operator=(Database&& other) noexcept;

    /** @brief Closes the owned SQLite connection. */
    ~Database();

    /**
     * @brief Opens or creates a SQLite database.
     *
     * The connection is opened for serialized, read-write access.
     *
     * @param path Filesystem path accepted by SQLite.
     * @param context Diagnostic context; defaults to the calling location.
     * @return The owning database object, or details of the SQLite open error.
     */
    [[nodiscard]]
    static Result<Database> open(
        std::string_view path,
        ErrorContext context = {
            .location = std::source_location::current()});

    /**
     * @brief Compiles exactly one executable SQLite statement.
     *
     * Empty SQL and additional executable statements are rejected. Trailing
     * whitespace and comments are allowed.
     *
     * @param sql SQL text to prepare.
     * @param context Diagnostic context; defaults to the calling location.
     * @return An owning prepared statement, or details of the SQLite prepare
     * error.
     */
    [[nodiscard]] Result<Statement> prepare(
        std::string_view sql,
        ErrorContext context = {
            .location = std::source_location::current()});

    /**
     * @brief Executes one statement with positional or named arguments.
     *
     * Ordinary values bind positionally. Calls using arg() bind by name. Named
     * and positional arguments cannot be mixed. Statements with result columns
     * are rejected before they are stepped.
     *
     * Returns SQLite's direct INSERT/UPDATE/DELETE row count. UPDATE counts
     * matched rows even if values are unchanged. Trigger changes, foreign-key
     * actions, and implicit REPLACE deletions are excluded. The count does not
     * imply a commit. For other statements, ignore the count: SQLite retains
     * the previous DML count. Do not concurrently use the same connection.
     *
     * @tparam Args Parameter value types.
     * @param sql SQL text containing parameters.
     * @param args Values to bind to those parameters.
     * @return SQLite's changes64 count, or a prepare, bind, or step error.
     */
    template <typename... Args>
    [[nodiscard]] Result<std::int64_t> execute(Sql sql, Args&&... args)
    {
        if constexpr (detail::check_arguments<Args...>())
        {
            ErrorContext context{.location = sql.location, .caller = Operation::execute};
            auto statement = query(sql, std::forward<Args>(args)...);
            if (!statement)
            {
                return std::unexpected(
                    detail::with_caller(std::move(statement.error()), Operation::execute));
            }

            return execute_prepared(*statement, sql.text, std::move(context));
        }
        return {};
    }

    /**
     * @brief Prepares a query and binds positional or named arguments.
     *
     * The returned statement has not been stepped. Call Statement::step() to
     * iterate over its rows.
     *
     * @tparam Args Parameter value types.
     * @param sql SQL text containing parameters.
     * @param args Values to bind to those parameters.
     * @return The prepared statement, or details of a prepare or bind error.
     */
    template <typename... Args>
    [[nodiscard]] Result<Statement> query(Sql sql, Args&&... args)
    {
        if constexpr (detail::check_arguments<Args...>())
        {
            ErrorContext context{.location = sql.location, .caller = Operation::query};
            auto statement = prepare(sql.text, context);
            if (!statement)
            {
                return std::unexpected(
                    detail::with_caller(std::move(statement.error()), Operation::query));
            }

            auto bound = statement->bind_all(context, std::forward<Args>(args)...);
            if (!bound)
            {
                return std::unexpected(
                    detail::with_caller(std::move(bound.error()), Operation::query));
            }

            return std::move(*statement);
        }
        return std::unexpected(Error{});
    }

    /**
     * @brief Reads all rows into owning structs, matching column names to fields.
     *
     * T must be a default-constructible public aggregate without base classes.
     * Each writable field must have exactly one matching column; extra columns
     * are ignored. Mapping is checked even when no rows are returned, before
     * executing the statement. Any failure discards the partial collection.
     * Names match case-sensitively, including aliases; default member initializers
     * do not replace missing columns. T needs at least one directly declared field;
     * references, bit-fields, and unsupported value types are rejected.
     * An empty result is a successful empty vector. Values returned by built-in
     * adapters own their storage. Failures after stepping do not roll back writes;
     * use an explicit transaction when rollback is needed.
     * @tparam T Public aggregate result type with readable, writable fields.
     * @tparam Args Bound argument types; positional and named values cannot mix.
     * @param sql One SQL statement with result columns, including RETURNING.
     * @param args Values to bind through SQLite's binding API.
     * @return All decoded rows, or the first preparation, binding, mapping,
     * execution, or decoding error.
     * @see execute, query
     */
    template <typename T, typename... Args>
    [[nodiscard]] Result<std::vector<T>> fetch(Sql sql, Args&&... args)
    {
        if constexpr (detail::check_row_type<T>() & detail::check_arguments<Args...>())
        {
            static constexpr auto members =
                std::define_static_array(std::meta::nonstatic_data_members_of(
                    ^^T, std::meta::access_context::unprivileged()));
            ErrorContext context{.location = sql.location,
                                 .caller = Operation::fetch,
                                 .row_type = std::string(utils::type_name<T>())};
            auto statement = query(sql, std::forward<Args>(args)...);
            if (!statement)
                return std::unexpected(detail::with_caller(
                    std::move(statement.error()), Operation::fetch, utils::type_name<T>()));

            if (sqlite3_column_count(statement->native_handle()) == 0)
            {
                context.operation = Operation::read;
                context.sql = sql.text;
                return std::unexpected(Error{
                    .kind = ErrorKind::result_rows_required,
                    .message = "fetch<T>() requires result columns; use execute() for commands",
                    .context = std::move(context),
                });
            }

            std::array<int, members.size()> columns{};
            std::size_t index = 0;
            template for (constexpr auto member : members)
            {
                auto column = detail::find_column(
                    statement->native_handle(), std::meta::identifier_of(member), context);
                if (!column)
                {
                    using Field = [:std::meta::type_of(member):];
                    column.error().context.cpp_type = utils::type_name<Field>();
                    return std::unexpected(std::move(column.error()));
                }
                columns[index++] = *column;
            }

            std::vector<T> rows;
            while (true)
            {
                context.row = rows.size() + 1;
                auto stepped = statement->step(context);
                if (!stepped) return std::unexpected(std::move(stepped.error()));
                if (!*stepped) return rows;

                // A successful step guarantees a current row.
                RowView row{statement->native_handle()};
                T value{};
                index = 0;
                template for (constexpr auto member : members)
                {
                    using Field = [:std::meta::type_of(member):];
                    auto field = row.get<Field>(columns[index++], sql.location);
                    if (!field)
                    {
                        field.error().context.caller = Operation::fetch;
                        field.error().context.row_type = context.row_type;
                        field.error().context.row = context.row;
                        field.error().context.field = std::meta::identifier_of(member);
                        return std::unexpected(std::move(field.error()));
                    }
                    value.[:member:] = std::move(*field);
                }
                rows.push_back(std::move(value));
            }
        }
        return {};
    }

    /**
     * @brief Returns the underlying SQLite connection handle.
     * @return A borrowed handle valid until this object is destroyed, moved
     * from, or move-assigned.
     */
    [[nodiscard]] sqlite3* native_handle() noexcept { return handle_; }

private:
    [[nodiscard]]
    Result<std::int64_t> execute_prepared(
        Statement& statement,
        std::string_view sql,
        ErrorContext context);

    /**
     * @brief Takes ownership of an existing SQLite connection handle.
     * @param handle Non-null handle to own.
     */
    explicit Database(sqlite3* handle) noexcept : handle_(handle) {}

    sqlite3* handle_{};
};

} // namespace sqlpp

////////////////////////////////
//~ yk: Error formatting implementations

namespace sqlpp
{

inline std::string_view
to_string(Operation operation) noexcept
{
    switch (operation)
    {
    case Operation::open:           return "open";
    case Operation::prepare:        return "prepare";
    case Operation::bind:           return "bind";
    case Operation::execute:        return "execute";
    case Operation::step:           return "step";
    case Operation::reset:          return "reset";
    case Operation::clear_bindings: return "clear bindings";
    case Operation::read:           return "read";
    case Operation::query:
        return "query";
    case Operation::fetch:
        return "fetch";
    case Operation::map:
        return "mapping";
    case Operation::unknown:        return "operation";
    }

    return "operation";
}

inline std::string_view
to_string(ErrorKind kind) noexcept
{
    switch (kind)
    {
    case ErrorKind::sqlite_failure:             return "SQLite failure";
    case ErrorKind::adapter_conversion:         return "adapter conversion";
    case ErrorKind::unknown_parameter:          return "unknown parameter";
    case ErrorKind::duplicate_parameter:
        return "duplicate parameter";
    case ErrorKind::parameter_count_mismatch:   return "parameter count mismatch";
    case ErrorKind::column_out_of_range:        return "column out of range";
    case ErrorKind::no_current_row:             return "no current row";
    case ErrorKind::unexpected_null:            return "unexpected NULL";
    case ErrorKind::sql_too_large:              return "SQL too large";
    case ErrorKind::no_statement:               return "no statement";
    case ErrorKind::multiple_statements:        return "multiple statements";
    case ErrorKind::result_rows_not_allowed:    return "result rows not allowed";
    case ErrorKind::result_rows_required:
        return "result rows required";
    case ErrorKind::missing_column:
        return "missing column";
    case ErrorKind::duplicate_column:
        return "duplicate column";
    }

    return "unknown error";
}

/** @brief Formats all available diagnostic fields for display. */
inline std::string
Error::toString(void) const
{
    const auto& context = this->context;
    const auto caller = context.caller == Operation::unknown ? context.operation : context.caller;
    std::string output = "sqlpp: " + std::string(to_string(caller));
    if (caller == Operation::fetch && !context.row_type.empty())
        output += "<" + context.row_type + ">";
    output += " failed";
    if (caller != context.operation)
        output += " during " + std::string(to_string(context.operation));
    output += ": " + this->message;
    output += "\nKind: " + std::string(to_string(this->kind));
    if (context.row)
        output += std::format("\n{}: {} (one-based)",
                              context.operation == Operation::step ? "Attempted result row"
                                                                   : "Result row",
                              *context.row);
    if (!context.field.empty())
        output +=
            "\nField: " + (context.row_type.empty() ? "" : context.row_type + "::") + context.field;
    if (!context.cpp_type.empty()) output += "\nC++ type: " + context.cpp_type;

    if (this->kind == ErrorKind::sqlite_failure && this->sqlite_code)
    {
        output += std::format(
            "\nSQLite code: {} ({})",
            *this->sqlite_code,
            sqlite3_errstr(*this->sqlite_code));
    }
    if (*this->context.location.file_name() != '\0')
    {
        output += std::format(
            "\nLocation: {}:{}",
            this->context.location.file_name(),
            this->context.location.line());
    }
    if (!this->context.sql.empty())
    {
        output += "\nSQL: " + this->context.sql;
    }
    if (this->context.column)
    {
        output += "\nColumn: ";
        if (!context.column_name.empty()) output += "\"" + context.column_name + "\" ";
        output += std::format("index {} (zero-based)", *context.column);
    }
    if (this->context.parameter)
    {
        output += std::format("\nParameter: {} (one-based)", *context.parameter);
        if (!context.parameter_name.empty()) output += " \"" + context.parameter_name + "\"";
    }
    else if (!context.parameter_name.empty())
        output += "\nParameter: \"" + context.parameter_name + "\"";

    return output;
}

inline std::ostream&
operator<<(std::ostream& stream, const Error& error)
{
    return stream << error.toString();
}

} // namespace sqlpp

////////////////////////////////
//~ yk: Statement implementations

namespace sqlpp
{

inline Statement::Statement(Statement&& other) noexcept
    : statement_(std::exchange(other.statement_, nullptr)) {}

inline Statement&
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

inline Statement::~Statement()
{
    if (statement_)
    {
        sqlite3_finalize(statement_);
    }
}

inline Error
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

inline int
Statement::parameter_count() const noexcept
{
    return sqlite3_bind_parameter_count(statement_);
}

inline Result<bool>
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

inline Result<void>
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
inline Result<void>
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

inline Result<int>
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
        context.parameter_name = parameter;
        return std::unexpected(Error{
            .kind = ErrorKind::unknown_parameter,
            .sqlite_code = std::nullopt,
            .message = "Unknown SQL parameter '" + parameter + "'",
            .context = std::move(context),
        });
    }
    return index;
}

inline Result<void>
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

inline Result<RowView>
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

inline Error
Statement::make_adapter_error(
    AdapterError error,
    Operation operation,
    int parameter,
    ErrorContext context) const
{
    context.parameter = parameter;
    const char* name = statement_ ? sqlite3_bind_parameter_name(statement_, parameter) : nullptr;
    context.parameter_name = name ? name : "";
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

////////////////////////////////
//~ yk: Database implementations

namespace sqlpp
{
namespace detail
{

/**
 * @brief Builds an Error from an SQLite result and optional connection.
 * @param database SQLite Connection.
 * @param code Primary SQLite result code.
 * @param operation Operation that failed.
 * @param sql SQL associated with the failure, if any.
 * @return Error containing the available SQLite diagnostics.
 */
inline Error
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

} // namespace detail

inline Database::Database(Database&& other) noexcept
    : handle_(std::exchange(other.handle_, nullptr)) {}

inline Database&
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

inline Database::~Database()
{
    if (handle_)
    {
        sqlite3_close_v2(handle_);
    }
}

inline Result<Database>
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
        Error error = detail::sqlite_error(
            handle, result, Operation::open, std::move(context));
        if (handle)
        {
            sqlite3_close(handle);
        }
        return std::unexpected(std::move(error));
    }

    return Database{handle};
}

inline Result<std::int64_t>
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
                       "produces rows; use fetch<T>()",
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
            .message = "execute() unexpectedly produced a row; use fetch<T>()",
            .context = std::move(context),
        });
    }

    return sqlite3_changes64(handle_);
}

inline Result<Statement>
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
            detail::sqlite_error(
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
        Error error = detail::sqlite_error(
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

#endif // __cpp_impl_reflection

#endif // SQLPP_HPP
