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

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <iterator>
#include <limits>
#include <memory>
#include <meta>
#include <optional>
#include <ostream>
#include <source_location>
#include <span>
#include <sqlite3.h>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

////////////////////////////////
//~ yk: Errors and diagnostic utilities

/** @brief SQLite ownership, typed queries, and structured errors. */
namespace sqlpp
{

/** @brief Operation being performed at the current context. */
enum class Operation
{
    unknown,       ///< No specific operation is recorded.
    open,          ///< Open a SQLite connection.
    prepare,       ///< Compile SQL into a prepared statement.
    bind,          ///< Bind a value to a parameter.
    execute,       ///< Run a statement without result rows.
    step,          ///< Advance prepared-statement execution.
    reset,         ///< Rewind a prepared statement.
    clearBindings, ///< Replace bound values with NULL.
    read,          ///< Decode a column value.
    query,         ///< Prepare and bind a low-level statement.
    fetch,         ///< Fetch an owning collection of decoded rows.
    fetchOne,      ///< Fetch at most one decoded row.
    map,           ///< Match result columns to reflected fields.
    stream,        ///< Read decoded rows incrementally.
};

/** @brief Classifies native SQLite and library validation failures. */
enum class ErrorKind
{
    sqliteFailure,          ///< SQLite reported a native failure.
    adapterConversion,      ///< A value adapter rejected a conversion.
    unknownParameter,       ///< A named parameter does not exist in the SQL.
    duplicateParameter,     ///< The same named parameter was supplied more than once.
    parameterCountMismatch, ///< Bound arguments do not cover the statement parameters.
    columnOutOfRange,       ///< A zero-based column index is outside the result.
    noCurrentRow,           ///< No result row is currently available.
    unexpectedNull,         ///< SQL NULL was read into a non-optional type.
    sqlTooLarge,            ///< SQL exceeds the supported SQLite text length.
    noStatement,            ///< SQL contains no executable statement.
    multipleStatements,     ///< SQL contains more than one executable statement.
    resultRowsNotAllowed,   ///< execute() received a statement with result columns.
    resultRowsRequired,     ///< fetch(), fetchOne(), prepare<T>(), or stream() received no result columns.
    missingColumn,          ///< A reflected field has no matching result column.
    duplicateColumn,        ///< A reflected field matches more than one result column.
    multipleRows,           ///< fetchOne() received more than one result row.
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
    std::optional<std::size_t> row{};         ///< One-based result row, or attempted row for step failures.
    std::string rowType{};                   ///< Reflected result type, when available.
    std::string field{};                     ///< Reflected field name, when available.
    std::string cppType{};                   ///< C++ value type associated with the failure.
    std::string columnName{};                ///< SQLite result-column name, when available.
    std::string parameterName{};             ///< SQL parameter name, when available.
};

/** @brief Stored diagnostic payload owned by Error on the cold failure path. */
struct ErrorData
{
    ErrorKind kind{};                 ///< Structured error classification.
    std::optional<int> sqliteCode{};  ///< Native SQLite result code; absent for library validation errors.
    std::string message{};            ///< Human-readable explanation of the failure.
    ErrorContext context{};           ///< SQL, source location, and available value context.
};

/** @brief Compact owning handle to diagnostic information for a failed operation. */
class Error
{
public:
    /** @brief Creates an empty error handle. */
    Error() = default;

    /** @brief Allocates error details on the cold failure path. */
    [[gnu::cold, gnu::noinline]] Error(ErrorData data)
        : data_(std::make_unique<ErrorData>(std::move(data))) { }

    /** @brief Copies the error and its diagnostic payload. */
    Error(const Error& other)
        : data_(other.data_ ? std::make_unique<ErrorData>(*other.data_) : nullptr) { }

    /** @brief Replaces this error with a copy of another error. */
    Error& operator=(const Error& other)
    {
        if (this != &other)
        {
            data_ = other.data_ ? std::make_unique<ErrorData>(*other.data_) : nullptr;
        }
        return *this;
    }

    /** @brief Transfers ownership of the error payload. */
    Error(Error&&) noexcept = default;
    /** @brief Replaces this error by moving from another error. */
    Error& operator=(Error&&) noexcept = default;
    /** @brief Destroys the owned error payload. */
    ~Error() = default;

    /** @brief Returns the structured error classification. */
    [[nodiscard]] ErrorKind kind() const noexcept { return data_ ? data_->kind : ErrorKind{}; }

    /** @brief Returns the native SQLite result code, when present. */
    [[nodiscard]] std::optional<int> sqliteCode() const noexcept
    {
        return data_ ? data_->sqliteCode : std::nullopt;
    }

    /** @brief Returns the human-readable explanation of the failure. */
    [[nodiscard]] const std::string& message() const noexcept
    {
        return data_ ? data_->message : emptyString();
    }

    /** @brief Returns a mutable reference to the explanation message. */
    [[nodiscard]] std::string& message() { return ensureData().message; }

    /** @brief Returns the SQL, source location, and value context. */
    [[nodiscard]] const ErrorContext& context() const noexcept
    {
        return data_ ? data_->context : emptyContext();
    }

    /** @brief Returns a mutable reference to the diagnostic context. */
    [[nodiscard]] ErrorContext& context() { return ensureData().context; }

    /** @brief Formats all available diagnostic fields for display. */
    [[nodiscard]] std::string toString() const;

private:
    static const std::string& emptyString() noexcept
    {
        static const std::string EMPTY{};
        return EMPTY;
    }

    static const ErrorContext& emptyContext() noexcept
    {
        static const ErrorContext EMPTY{};
        return EMPTY;
    }

    ErrorData& ensureData()
    {
        if (!data_) data_ = std::make_unique<ErrorData>();
        return *data_;
    }

    std::unique_ptr<ErrorData> data_{};
};

/** @brief Returns a display name for an operation. */
[[nodiscard]] std::string_view toString(Operation operation) noexcept;
/** @brief Returns a display name for an error classification. */
[[nodiscard]] std::string_view toString(ErrorKind kind) noexcept;

/** @brief Free-function form of Error::toString(). */
[[nodiscard]] inline std::string formatError(const Error& error)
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
typeName()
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
    sqliteFailure,     ///< A SQLite binding or access operation failed.
    conversionFailure, ///< The C++ value or SQLite storage cannot be converted.
};

/** @brief Adapter failure before SQL and call-site context is attached. */
class AdapterError
{
public:
    /** @brief Creates an empty adapter error handle. */
    AdapterError() = default;

    /** @brief Copies the adapter error and its payload. */
    AdapterError(const AdapterError& other)
        : data_(other.data_ ? std::make_unique<Data>(*other.data_) : nullptr) { }

    /** @brief Replaces this adapter error with a copy of another. */
    AdapterError& operator=(const AdapterError& other)
    {
        if (this != &other)
        {
            data_ = other.data_ ? std::make_unique<Data>(*other.data_) : nullptr;
        }
        return *this;
    }

    /** @brief Transfers ownership of the adapter error payload. */
    AdapterError(AdapterError&&) noexcept = default;
    /** @brief Replaces this adapter error by moving from another. */
    AdapterError& operator=(AdapterError&&) noexcept = default;
    /** @brief Destroys the owned adapter error payload. */
    ~AdapterError() = default;

    /** @brief Returns whether SQLite failed or value conversion failed. */
    [[nodiscard]] AdapterErrorKind kind() const noexcept
    {
        return data_ ? data_->kind : AdapterErrorKind{};
    }

    /** @brief Returns the native SQLite code for sqliteFailure, when present. */
    [[nodiscard]] std::optional<int> sqliteCode() const noexcept
    {
        return data_ ? data_->sqliteCode : std::nullopt;
    }

    /** @brief Returns the human-readable explanation of the failure. */
    [[nodiscard]] const std::string& message() const noexcept
    {
        return data_ ? data_->message : emptyString();
    }

    /** @brief Moves the explanation message out of this adapter error. */
    [[nodiscard]] std::string takeMessage() noexcept
    {
        return data_ ? std::move(data_->message) : std::string{};
    }

    /** @brief Creates an adapter error from a native SQLite failure code. */
    [[gnu::cold, gnu::noinline]] static AdapterError sqliteFailure(int code)
    {
        return AdapterError{Data{
            .kind = AdapterErrorKind::sqliteFailure,
            .sqliteCode = code,
            .message = {},
        }};
    }

    /** @brief Creates an adapter error explaining a rejected value conversion. */
    [[gnu::cold, gnu::noinline]] static AdapterError conversionFailure(std::string message)
    {
        return AdapterError{Data{
            .kind = AdapterErrorKind::conversionFailure,
            .sqliteCode = std::nullopt,
            .message = std::move(message),
        }};
    }

private:
    struct Data
    {
        AdapterErrorKind kind{};
        std::optional<int> sqliteCode{};
        std::string message{};
    };

    explicit AdapterError(Data data) : data_(std::make_unique<Data>(std::move(data))) {}

    static const std::string& emptyString() noexcept
    {
        static const std::string EMPTY{};
        return EMPTY;
    }

    std::unique_ptr<Data> data_{};
};

/** @brief Adapter value or conversion/native failure, before public context is added. */
template <typename T>
using AdapterResult = std::expected<T, AdapterError>;

/** @brief Converts SQLITE_OK to success and any other code to an adapter error. */
inline AdapterResult<void> sqliteResult(int code)
{
    if (code == SQLITE_OK) [[likely]]
        return {};

    return std::unexpected(AdapterError::sqliteFailure(code));
}

namespace detail
{
struct SqliteDeleter
{
    void operator()(sqlite3* handle) const noexcept { sqlite3_close_v2(handle); }
    void operator()(sqlite3_stmt* statement) const noexcept { sqlite3_finalize(statement); }
};

using DatabaseHandle = std::unique_ptr<sqlite3, SqliteDeleter>;
using StatementHandle = std::unique_ptr<sqlite3_stmt, SqliteDeleter>;

struct CallSite
{
    std::source_location location{};
    Operation caller{Operation::unknown};
    std::string_view rowType{};

    [[nodiscard]] ErrorContext toContext(Operation operation = Operation::unknown, std::string_view sql = {}) const
    {
        return {
            .operation = operation,
            .sql = std::string(sql),
            .location = location,
            .caller = caller,
            .rowType = std::string(rowType),
        };
    }
};

[[gnu::cold, gnu::noinline]] inline Error
sqliteError(sqlite3* database, int code, Operation operation, CallSite site, std::string_view sql = {})
{
    return ErrorData{
        .kind = ErrorKind::sqliteFailure,
        .sqliteCode = code,
        .message = database ? sqlite3_errmsg(database) : sqlite3_errstr(code),
        .context = site.toContext(operation, sql),
    };
}

[[gnu::cold, gnu::noinline]] inline Error
statementError(sqlite3_stmt* statement, int code, Operation operation, CallSite site)
{
    const char* sql = statement ? sqlite3_sql(statement) : nullptr;
    return sqliteError(
        statement ? sqlite3_db_handle(statement) : nullptr, code, operation, site, sql ? sql : "");
}

[[gnu::cold, gnu::noinline]] inline Error
adapterError(sqlite3_stmt* statement,
             AdapterError error,
             Operation operation,
             ErrorContext context)
{
    const char* sql = statement ? sqlite3_sql(statement) : nullptr;
    context.operation = operation;
    context.sql = sql ? sql : "";
    if (error.kind() == AdapterErrorKind::sqliteFailure)
    {
        sqlite3* database = statement ? sqlite3_db_handle(statement) : nullptr;
        const int CODE = error.sqliteCode().value_or(SQLITE_ERROR);
        return ErrorData{
            .kind = ErrorKind::sqliteFailure,
            .sqliteCode = CODE,
            .message = database ? sqlite3_errmsg(database) : sqlite3_errstr(CODE),
            .context = std::move(context),
        };
    }
    return ErrorData{
        .kind = ErrorKind::adapterConversion,
        .message = error.takeMessage(),
        .context = std::move(context),
    };
}

[[gnu::cold, gnu::noinline]] inline Error
bindAdapterError(sqlite3_stmt* statement,
                 AdapterError error,
                 int parameter,
                 std::string_view cppType,
                 CallSite site)
{
    ErrorContext context = site.toContext(Operation::bind);
    context.parameter = parameter;
    const char* name = statement ? sqlite3_bind_parameter_name(statement, parameter) : nullptr;
    context.parameterName = name ? name : "";
    context.cppType = std::string(cppType);
    return adapterError(statement, std::move(error), Operation::bind, std::move(context));
}

inline std::string_view
storageName(int type)
{
    switch (type)
    {
    case SQLITE_INTEGER:    return "INTEGER";
    case SQLITE_FLOAT:      return "REAL";
    case SQLITE_TEXT:       return "TEXT";
    case SQLITE_BLOB:       return "BLOB";
    default:                return "NULL";
    }
}

[[gnu::cold, gnu::noinline]] inline AdapterError
storageMismatchError(int actual, int expected)
{
    return AdapterError::conversionFailure(
        std::format("Expected SQLite {}, got {}", storageName(expected), storageName(actual)));
}

inline AdapterResult<void>
requireStorage(int actual, int expected)
{
    if (actual == expected || (expected == SQLITE_FLOAT && actual == SQLITE_INTEGER)) [[likely]]
        return {};
    return std::unexpected(storageMismatchError(actual, expected));
}
} // namespace detail

/**
 * @brief Customization point for binding and reading C++ values.
 *
 * A specialization may provide bind(), read(), or both. The bindable and
 * readable concepts expose only operations supplied by the specialization.
 * bind(sqlite3_stmt*, int, value) must return AdapterResult<void> and receives
 * a one-based parameter index. read(sqlite3_stmt*, int, int) must return
 * AdapterResult<T> and receives a zero-based column index and its SQLite
 * storage class on the current row. Readers are responsible for returned-value
 * lifetimes. See the adapter guide.
 */
template <typename T>
struct sqlite_adapter;

/** @brief Built-in value adapter for std::nullptr_t. */
template<>
struct sqlite_adapter<std::nullptr_t>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, std::nullptr_t)
    {
        return sqliteResult(sqlite3_bind_null(statement, index));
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
        if constexpr (std::is_unsigned_v<T> && sizeof(T) == sizeof(std::int64_t))
        {
            if (static_cast<std::uint64_t>(value) >
                static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
            {
                return std::unexpected(AdapterError::conversionFailure(
                    std::format("Integer value {} cannot be represented as SQLite INTEGER", static_cast<std::uint64_t>(value))));
            }
        }

        return sqliteResult(sqlite3_bind_int64(
            statement, index, static_cast<std::int64_t>(value)));
    }

    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<T> read(sqlite3_stmt* statement, int column, int storageType)
    {
        auto storage = detail::requireStorage(storageType, SQLITE_INTEGER);
        if (!storage) [[unlikely]] return std::unexpected(std::move(storage.error()));
        const std::int64_t VALUE = sqlite3_column_int64(statement, column);
        if constexpr (!(std::is_signed_v<T> && sizeof(T) == sizeof(std::int64_t)))
        {
            const bool FITS = [&]
            {
                if constexpr (std::is_signed_v<T>)
                    return VALUE >= static_cast<std::int64_t>(std::numeric_limits<T>::lowest()) &&
                           VALUE <= static_cast<std::int64_t>(std::numeric_limits<T>::max());
                else
                    return VALUE >= 0 && static_cast<std::uint64_t>(VALUE) <= static_cast<std::uint64_t>(std::numeric_limits<T>::max());
            }();
            if (!FITS)
            {
                return std::unexpected(AdapterError::conversionFailure(
                    std::format("Integer value {} cannot be represented as {}", VALUE, sqlpp::utils::typeName<T>())));
            }
        }

        return static_cast<T>(VALUE);
    }
};

/** @brief REAL adapter accepting INTEGER or REAL on read, with checked finite ranges. */
template <std::floating_point T>
struct sqlite_adapter<T>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, T value)
    {
        if constexpr (static_cast<long double>(std::numeric_limits<T>::max()) >
                      static_cast<long double>(std::numeric_limits<double>::max()))
        {
            if (std::isfinite(value) && (value < -std::numeric_limits<double>::max() ||
                                         value > std::numeric_limits<double>::max()))
            {
                return std::unexpected(AdapterError::conversionFailure(
                    "Floating-point value cannot be represented as SQLite REAL"));
            }
        }
        return sqliteResult(sqlite3_bind_double(statement, index, static_cast<double>(value)));
    }

    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<T> read(sqlite3_stmt* statement, int column, int storageType)
    {
        auto storage = detail::requireStorage(storageType, SQLITE_FLOAT);
        if (!storage) [[unlikely]] return std::unexpected(std::move(storage.error()));
        const double VALUE = sqlite3_column_double(statement, column);
        if constexpr (static_cast<long double>(std::numeric_limits<T>::max()) <
                      static_cast<long double>(std::numeric_limits<double>::max()))
        {
            if (std::isfinite(VALUE))
            {
                const auto EXTENDED = static_cast<long double>(VALUE);
                const auto MINIMUM = static_cast<long double>(std::numeric_limits<T>::lowest());
                const auto MAXIMUM = static_cast<long double>(std::numeric_limits<T>::max());

                if (EXTENDED < MINIMUM || EXTENDED > MAXIMUM)
                {
                    return std::unexpected(AdapterError::conversionFailure(
                        std::format("Floating-point value {} cannot be represented as {}", VALUE, sqlpp::utils::typeName<T>())));
                }
            }
        }

        return static_cast<T>(VALUE);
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

        return sqliteResult(sqlite3_bind_text64(
            statement, index, data, static_cast<sqlite3_uint64>(value.size()),
            SQLITE_TRANSIENT, SQLITE_UTF8));
    }
};

/** @brief Built-in value adapter for bool. */
template<>
struct sqlite_adapter<bool>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, bool value)
    {
        return sqliteResult(sqlite3_bind_int(statement, index, value ? 1 : 0));
    }

    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<bool> read(sqlite3_stmt* statement, int column, int storageType)
    {
        auto storage = detail::requireStorage(storageType, SQLITE_INTEGER);
        if (!storage) [[unlikely]] return std::unexpected(std::move(storage.error()));
        return sqlite3_column_int64(statement, column) != 0;
    }
};

/** @brief Built-in value adapter for std::string. */
template<>
struct sqlite_adapter<std::string>
{
    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<std::string> read(sqlite3_stmt* statement, int column, int storageType)
    {
        auto storage = detail::requireStorage(storageType, SQLITE_TEXT);
        if (!storage) [[unlikely]] return std::unexpected(std::move(storage.error()));
        const auto* text = sqlite3_column_text(statement, column);
        if (!text)
        {
            sqlite3* database = sqlite3_db_handle(statement);

            if (database && sqlite3_errcode(database) == SQLITE_NOMEM)
            {
                return std::unexpected(AdapterError::sqliteFailure(SQLITE_NOMEM));
            }

            return std::string{};
        }

        const int SIZE = sqlite3_column_bytes(statement, column);
        return std::string{
            reinterpret_cast<const char*>(text),
            static_cast<std::size_t>(SIZE),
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
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, const Blob& value)
    {
        // SQLite interprets a null pointer as SQL NULL regardless of size.
        static constexpr std::byte EMPTY{};

        const void* data = value.empty()
            ? static_cast<const void*>(&EMPTY)
            : static_cast<const void*>(value.data());

        return sqliteResult(sqlite3_bind_blob64(
            statement, index, data, static_cast<sqlite3_uint64>(value.size()),
            SQLITE_TRANSIENT));
    }

    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<Blob> read(sqlite3_stmt* statement, int column, int storageType)
    {
        auto storage = detail::requireStorage(storageType, SQLITE_BLOB);
        if (!storage) [[unlikely]] return std::unexpected(std::move(storage.error()));
        const int SIZE = sqlite3_column_bytes(statement, column);
        if (SIZE == 0)
        {
            return Blob{};
        }

        const void* data = sqlite3_column_blob(statement, column);
        if (!data)
        {
            sqlite3* database = sqlite3_db_handle(statement);
            const int CODE = database ? sqlite3_errcode(database) : SQLITE_NOMEM;
            return std::unexpected(AdapterError::sqliteFailure(CODE));
        }

        const auto* first = static_cast<const std::byte*>(data);
        return Blob{first, first + static_cast<std::size_t>(SIZE)};
    }
};

/** @brief Removes reference and cv qualifiers from an argument type. */
template<typename T>
using raw_value_t = std::remove_cvref_t<T>;

/** @brief Whether T is a character array accepted as text input. */
template<typename T>
inline constexpr bool IS_CHARACTER_ARRAY_V =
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
    || IS_CHARACTER_ARRAY_V<T>;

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
concept readable = requires(sqlite3_stmt* statement, int column, int storageType)
{
    {
        sqlite_adapter<std::remove_cvref_t<T>>::read(statement, column, storageType)
    } -> std::same_as<AdapterResult<std::remove_cvref_t<T>>>;
};

namespace detail
{
// Plain text keeps the diagnostic visible in terminals, IDEs, and captured build logs.
consteval std::string
compileError(std::string_view message)
{
    std::string text = "\n\n==================== SQLPP ERROR ====================\n";
    const auto FIX = message.find("; ");
    text += message.substr(0, FIX);
    if (FIX != std::string_view::npos)
    {
        text += "\n\nFix: ";
        text += message.substr(FIX + 2);
    }
    text += "\n=====================================================\n";
    return text;
}

template <typename T, std::size_t Index = 0>
consteval bool
checkBindingType()
{
    constexpr bool VALID = bindable<T>;
    if constexpr (!VALID)
    {
        constexpr auto MESSAGE = []
        {
            std::string text = "sqlpp: unsupported binding type '";
            text += utils::typeName<raw_value_t<T>>();
            text += "'";
            if constexpr (Index != 0)
            {
                text += " for argument ";
                char digits[24]{};
                auto [end, _] = std::to_chars(digits, digits + sizeof(digits), Index);
                text.append(digits, end);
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
            return compileError(text);
        };
        static_assert(VALID, MESSAGE());
    }
    return VALID;
}

template <typename T>
consteval std::string
readTypeMessage(std::string_view field = {}, std::string_view row = {})
{
    std::string text = "sqlpp: unsupported result type";
    if (!field.empty()) text += " for field '" + std::string(field) + "'";
    if (!row.empty()) text += " in '" + std::string(row) + "'";
    text += ": '" + std::string(utils::typeName<T>()) + "'";
    if constexpr (requires(sqlite3_stmt* stmt) {
                      sqlite_adapter<std::remove_cvref_t<T>>::read(stmt, 0, SQLITE_INTEGER);
                  })
        text += "; sqlite_adapter<T>::read() must return sqlpp::AdapterResult<T>";
    else
        text += "; provide sqlpp::sqlite_adapter<T>::read(sqlite3_stmt*, int, int) returning "
                "sqlpp::AdapterResult<T>";
    return compileError(text);
}
} // namespace detail

/** @brief Whether a type is a std::optional specialization. */
template <typename T>
inline constexpr bool IS_OPTIONAL_V = false;

/** @brief Recognizes nullable std::optional values. */
template <typename T>
inline constexpr bool IS_OPTIONAL_V<std::optional<T>> = true;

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
            return sqliteResult(sqlite3_bind_null(statement, index));
        }

        using value_type = adapter_value_t<const T&>;

        return sqlite_adapter<value_type>::bind(statement, index, *value);
    }

    /** @brief Decodes a zero-based column, checking storage class and representable range. */
    static AdapterResult<std::optional<T>> read(sqlite3_stmt* statement, int column, int storageType)
    requires readable<T>
    {
        if (storageType == SQLITE_NULL)
        {
            return std::nullopt;
        }
        return sqlite_adapter<T>::read(statement, column, storageType);
    }
};

/** @brief Built-in value adapter for std::nullopt_t. */
template<>
struct sqlite_adapter<std::nullopt_t>
{
    /** @brief Binds this value at a one-based index; reports conversion or SQLite errors. */
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, std::nullopt_t)
    {
        return sqliteResult(sqlite3_bind_null(statement, index));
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
    template <typename T>
    [[nodiscard]]
    Result<std::remove_cvref_t<T>>
    get(int column, std::source_location location = std::source_location::current()) const
    {
        if constexpr (!readable<T>)
        {
            constexpr bool VALID = readable<T>;
            static_assert(VALID, detail::readTypeMessage<T>());
            return std::unexpected(Error{});
        }
        else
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
                    .cppType = std::string(utils::typeName<std::remove_cvref_t<T>>()),
                    .columnName = name ? name : "",
                };
            };

            if (!statement_ || sqlite3_data_count(statement_) == 0)
            {
                return std::unexpected(Error{ErrorData{
                    .kind = ErrorKind::noCurrentRow,
                    .message = "The row is no longer available",
                    .context = context(),
                }});
            }

            const int COUNT = sqlite3_column_count(statement_);
            if (column < 0 || column >= COUNT)
            {
                return std::unexpected(Error{ErrorData{
                    .kind = ErrorKind::columnOutOfRange,
                    .message = std::format(
                        "Column index {} is out of range; valid indexes are [0, {})", column, COUNT),
                    .context = context(),
                }});
            }

            const int STORAGE = sqlite3_column_type(statement_, column);
            if constexpr (!IS_OPTIONAL_V<std::remove_cvref_t<T>>)
            {
                if (STORAGE == SQLITE_NULL)
                {
                    return std::unexpected(Error{ErrorData{
                        .kind = ErrorKind::unexpectedNull,
                        .message = "Cannot read SQL NULL into a non-nullable C++ type; use "
                                   "std::optional<T> for nullable columns",
                        .context = context(),
                    }});
                }
            }

            return sqlite_adapter<std::remove_cvref_t<T>>::read(statement_, column, STORAGE)
                .transform_error([&](AdapterError error)
                {
                    return detail::adapterError(
                        statement_, std::move(error), Operation::read, context());
                });
        }
    }

private:
    friend class Statement;
    friend class Database;

    explicit RowView(sqlite3_stmt* statement) noexcept : statement_(statement) {}

    sqlite3_stmt* statement_{};
};


} // namespace sqlpp

////////////////////////////////
//~ yk: Reflected row mapping

namespace sqlpp::detail
{
template <typename T>
inline constexpr auto ROW_MEMBERS_V = std::define_static_array(
    std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unprivileged()));

template <typename T>
consteval bool
checkRowType()
{
    if constexpr (!std::is_class_v<T> || !std::is_aggregate_v<T>)
    {
        static_assert(std::is_class_v<T> && std::is_aggregate_v<T>,
                      compileError("sqlpp: fetch<T> requires a public aggregate struct"));
        return false;
    }
    else if constexpr (!std::meta::bases_of(^^T, std::meta::access_context::unprivileged()).empty())
    {
        static_assert(std::meta::bases_of(^^T, std::meta::access_context::unprivileged()).empty(),
                      compileError("sqlpp: fetched structs must not have base classes"));
        return false;
    }
    else
    {
        constexpr auto& MEMBERS = ROW_MEMBERS_V<T>;
        static_assert(!MEMBERS.empty(), compileError("sqlpp: fetched structs must have at least one field"));
        constexpr bool FIELDS_VALID = []
        {
            bool valid = !MEMBERS.empty();
            template for (constexpr auto MEMBER : MEMBERS)
            {
                using Field = [:std::meta::type_of(MEMBER):];
                constexpr bool WRITABLE = !std::is_reference_v<Field> &&
                                          std::is_assignable_v<Field&, Field> &&
                                          !std::meta::is_bit_field(MEMBER);
                constexpr auto NAME = std::meta::identifier_of(MEMBER);
                if constexpr (std::is_reference_v<Field>)
                    static_assert(!std::is_reference_v<Field>, compileError(std::string{"sqlpp: field '"} + std::string(NAME) + "' must not be a reference"));
                else if constexpr (std::meta::is_bit_field(MEMBER))
                    static_assert(!std::meta::is_bit_field(MEMBER), compileError(std::string{"sqlpp: field '"} + std::string(NAME) + "' must not be a bit-field"));
                else if constexpr (!WRITABLE)
                    static_assert(WRITABLE, compileError(std::string{"sqlpp: field '"} + std::string(NAME) + "' must be writable"));
                else
                {
                    constexpr bool CAN_READ = readable<Field>;
                    static_assert(CAN_READ, readTypeMessage<Field>(NAME, utils::typeName<T>()));
                }
                valid = valid && WRITABLE && readable<Field>;
            }
            return valid;
        }();
        if constexpr (FIELDS_VALID)
            static_assert(std::is_default_constructible_v<T>, compileError("sqlpp: fetched structs must be default constructible"));
        return FIELDS_VALID && std::is_default_constructible_v<T>;
    }
}

[[gnu::cold, gnu::noinline]] inline Error
columnMappingError(sqlite3_stmt* statement, std::string_view field, ErrorContext context, int first, int duplicate)
{
    context.operation = Operation::map;
    context.sql = sqlite3_sql(statement);
    context.field = field;
    if (duplicate != -1)
    {
        return ErrorData{
            .kind = ErrorKind::duplicateColumn,
            .message = std::format("Result columns at indexes {} and {} (zero-based) both "
                                   "match field '{}'; use distinct SQL aliases",
                                   first,
                                   duplicate,
                                   field),
            .context = std::move(context),
        };
    }

    std::string names;
    const int count = sqlite3_column_count(statement);
    for (int column = 0; column < count; ++column)
    {
        if (column != 0) names += ", ";
        const char* name = sqlite3_column_name(statement, column);
        names += "\"" + std::string(name ? name : "") + "\"";
    }
    return ErrorData{
        .kind = ErrorKind::missingColumn,
        .message = "No result column matches field '" + std::string(field) +
                   "'. Returned columns: " + names +
                   ". Column matching is case-sensitive; use an SQL alias to match the field name",
        .context = std::move(context),
    };
}
struct FieldMeta
{
    std::string_view name;
    std::string_view cppType;
};

struct SortedField
{
    std::string_view name;
    std::size_t index;
};

inline Result<void>
mapColumns(sqlite3_stmt* statement,
           CallSite site,
           std::string_view sql,
           std::span<const FieldMeta> fields,
           std::span<const SortedField> sorted,
           std::span<int> columns,
           std::span<int> duplicates)
{
    const int COUNT = sqlite3_column_count(statement);
    if (COUNT == 0)
    {
        return std::unexpected(Error{ErrorData{
            .kind = ErrorKind::resultRowsRequired,
            .message = std::format("{}<T>() requires result columns; use execute() for commands", toString(site.caller)),
            .context = site.toContext(Operation::read, sql),
        }});
    }

    std::ranges::fill(columns, -1);
    std::ranges::fill(duplicates, -1);
    for (int column = 0; column < COUNT; ++column)
    {
        const char* name = sqlite3_column_name(statement, column);
        if (!name) continue;
        const std::string_view KEY{name};
        const auto FIELD = std::ranges::lower_bound(sorted, KEY, {}, &SortedField::name);
        if (FIELD == sorted.end() || FIELD->name != KEY) continue;

        auto& first = columns[FIELD->index];
        auto& duplicate = duplicates[FIELD->index];
        if (first == -1) first = column;
        else if (duplicate == -1) duplicate = column;
    }

    for (std::size_t index = 0; index < fields.size(); ++index)
    {
        const int FIRST = columns[index];
        const int DUPLICATE = duplicates[index];
        if (FIRST == -1 || DUPLICATE != -1)
        {
            ErrorContext context = site.toContext(Operation::map);
            context.cppType = std::string(fields[index].cppType);
            return std::unexpected(columnMappingError(
                statement, fields[index].name, std::move(context), FIRST, DUPLICATE));
        }
    }
    return {};
}

[[gnu::cold, gnu::noinline]] inline Error
rowStepError(sqlite3_stmt* statement, int code, CallSite site, std::size_t row)
{
    Error error = statementError(statement, code, Operation::step, site);
    error.context().row = row;
    return error;
}

[[gnu::cold, gnu::noinline]] inline Error
multipleRowsError(sqlite3_stmt* statement, CallSite site)
{
    const char* sql = statement ? sqlite3_sql(statement) : nullptr;
    ErrorContext context = site.toContext(Operation::read, sql ? sql : "");
    context.row = 2;
    return ErrorData{
        .kind = ErrorKind::multipleRows,
        .message = "fetchOne<T>() expected at most one result row, but received more than one",
        .context = std::move(context),
    };
}

[[gnu::cold, gnu::noinline]] inline Error
rowReadError(sqlite3_stmt* statement,
             CallSite site,
             std::size_t row,
             FieldMeta field,
             int column,
             std::optional<AdapterError> adapterErr)
{
    const char* sql = sqlite3_sql(statement);
    const char* colName = sqlite3_column_name(statement, column);
    ErrorContext context = site.toContext(Operation::read, sql ? sql : "");
    context.column = column;
    context.row = row;
    context.field = std::string(field.name);
    context.cppType = std::string(field.cppType);
    context.columnName = colName ? colName : "";
    if (adapterErr)
        return adapterError(statement, std::move(*adapterErr), Operation::read, std::move(context));
    return ErrorData{
        .kind = ErrorKind::unexpectedNull,
        .message = "Cannot read SQL NULL into a non-nullable C++ type; use std::optional<T> for nullable columns",
        .context = std::move(context),
    };
}

template <typename T>
struct RowMapping
{
    static constexpr auto& MEMBERS = ROW_MEMBERS_V<T>;
    static constexpr auto FIELDS = []
    {
        std::array<FieldMeta, MEMBERS.size()> meta{};
        std::size_t index = 0;
        template for (constexpr auto MEMBER : MEMBERS)
        {
            using Field = [:std::meta::type_of(MEMBER):];
            meta[index++] = {std::meta::identifier_of(MEMBER), utils::typeName<Field>()};
        }
        return meta;
    }();
    static constexpr auto SORTED_FIELDS = []
    {
        std::array<SortedField, MEMBERS.size()> names{};
        for (std::size_t index = 0; index < names.size(); ++index)
            names[index] = {FIELDS[index].name, index};
        std::ranges::sort(names, {}, &SortedField::name);
        return names;
    }();

    std::array<int, MEMBERS.size()> columns{};

    [[nodiscard]] Result<void> map(sqlite3_stmt* statement, CallSite site, std::string_view sql)
    {
        std::array<int, MEMBERS.size()> duplicates;
        return mapColumns(statement, site, sql, FIELDS, SORTED_FIELDS, columns, duplicates);
    }

    [[nodiscard]] Result<void>
    decode(sqlite3_stmt* handle, CallSite site, std::size_t row, T& out) const
    {
        std::size_t index = 0;
        template for (constexpr auto MEMBER : MEMBERS)
        {
            using Field = [:std::meta::type_of(MEMBER):];
            const int COLUMN = columns[index];
            const int STORAGE = sqlite3_column_type(handle, COLUMN);
            if constexpr (!IS_OPTIONAL_V<Field>)
            {
                if (STORAGE == SQLITE_NULL) [[unlikely]]
                {
                    return std::unexpected(
                        rowReadError(handle, site, row, FIELDS[index], COLUMN, std::nullopt));
                }
            }
            auto field = sqlite_adapter<Field>::read(handle, COLUMN, STORAGE);
            if (!field) [[unlikely]]
            {
                return std::unexpected(rowReadError(
                    handle, site, row, FIELDS[index], COLUMN, std::move(field.error())));
            }
            out.[:MEMBER:] = std::move(*field);
            ++index;
        }
        return {};
    }
};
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
inline constexpr bool IS_NAMED_ARGUMENT_V = false;

/** @brief Recognizes a named argument wrapper. */
template <typename T>
inline constexpr bool IS_NAMED_ARGUMENT_V<NamedArg<T>> = true;

/** @brief A NamedArg after removing reference and cv qualifiers. */
template <typename T>
concept named_argument = IS_NAMED_ARGUMENT_V<std::remove_cvref_t<T>>;

namespace detail
{
template <std::size_t Index, typename T>
consteval bool
checkArgument()
{
    if constexpr (named_argument<T>)
        return checkBindingType<decltype(std::declval<T>().value), Index>();
    else return checkBindingType<T, Index>();
}

template <typename... Args>
consteval bool
checkArguments()
{
    constexpr bool MIXED = (named_argument<Args> || ...) && !(named_argument<Args> && ...);
    static_assert(
        !MIXED,
        compileError(
            "sqlpp: Cannot mix positional values and sqlpp::arg() named arguments in one call"));
    if constexpr (MIXED) return false;
    else
        return []<std::size_t... I>(std::index_sequence<I...>)
        {
            return (checkArgument<I + 1, Args>() & ... & true);
        }(std::index_sequence_for<Args...>{});
}
} // namespace detail

template <typename T>
class Query;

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
    Statement(Statement&& other) noexcept = default;

    /**
     * @brief Replaces this statement with one owned by another object.
     * @param other Statement to move from; it is left without a handle.
     * @return This object.
     */
    Statement& operator=(Statement&& other) noexcept = default;

    /** @brief Finalizes the owned SQLite statement. */
    ~Statement() = default;

    /**
     * @brief Binds a supported C++ value to a one-based parameter index.
     * @param index Parameter index.
     * @param value Value to bind.
     * @param location Call site to attach to failures.
     * @return Success, or details of an unknown parameter or SQLite bind error.
     */
    template <typename T>
    [[nodiscard]] Result<void>
    bind( int index, T&& value, std::source_location location = std::source_location::current())
    {
        if constexpr (detail::checkBindingType<T>())
            return bindValue(index, std::forward<T>(value), {.location = location});
        return {};
    }

    /**
     * @brief Binds a value by SQL parameter name.
     * @param name Name with or without a colon, at-sign, or dollar prefix.
     * @param value Value copied or converted by the selected adapter.
     * @param location Call site to attach to failures.
     * @return Success, or an unknown-parameter, SQLite, or conversion error.
     */
    template <typename T>
    [[nodiscard]]
    Result<void> bind( std::string_view name, T&& value, std::source_location location = std::source_location::current())
    {
        if constexpr (detail::checkBindingType<T>())
        {
            const detail::CallSite SITE{.location = location};
            return parameterIndex(name, SITE).and_then([&](int index)
            {
                return bindValue(index, std::forward<T>(value), SITE);
            });
        }
        return {};
    }

    /**
     * @brief Returns the number of bind parameters in the statement.
     * Sparse numbered placeholders such as `?5` use SQLite's highest-index count.
     * @return SQLite bind parameter count.
     */
    [[nodiscard]] int parameterCount() const noexcept;

    /**
     * @brief Binds a NamedArg using the matching typed bind overload.
     * @tparam T Bound value type.
     * @param argument Parameter name and value to bind.
     * @param location Call site to attach to failures.
     * @return Success, or details of the bind error.
     */
    template <typename T>
    [[nodiscard]] Result<void>
    bind( const NamedArg<T>& argument, std::source_location location = std::source_location::current())
    {
        return bind(argument.name, argument.value, location);
    }

    /**
     * @brief Executes this prepared statement with positional or named arguments.
     *
     * Rewinds the statement, binds all arguments, steps to completion, and resets
     * the statement so it can be reused cleanly. Statements with result columns
     * are rejected before stepping.
     *
     * @tparam Args Parameter value types.
     * @param args Values to bind to the statement parameters.
     * @return SQLite's changes64 count, or a bind, row-check, or step error.
     */
    template <typename... Args>
    [[nodiscard]] Result<std::int64_t> execute(Args&&... args)
    {
        if constexpr (detail::checkArguments<Args...>())
        {
            const detail::CallSite SITE{.location = location_, .caller = Operation::execute};
            sqlite3_reset(statement_.get());
            if (auto bound = bindAll(SITE, std::forward<Args>(args)...); !bound)
                return std::unexpected(std::move(bound.error()));

            return stepExecute(SITE, true);
        }
        return {};
    }

    /**
     * @brief Advances the statement to its next result.
     * @param location Call site to attach to failures.
     * @return `true` when a row is available, `false` when execution has
     * completed, or details of the SQLite step error.
     */
    [[nodiscard]] Result<bool> step(std::source_location location = std::source_location::current());

    /**
     * @brief Returns a borrowed view of the current result row.
     *
     * A row is available only after step() returns true. The view is
     * invalidated by another step(), reset(), move, assignment, or destruction.
     * Invalidated views must not be used.
     *
     * @param location Call site to attach to failures.
     * @return A borrowed row view, or an error when no row is available.
     */
    [[nodiscard]] Result<RowView> currentRow(std::source_location location = std::source_location::current()) const;

    /**
     * @brief Rewinds the statement while preserving existing bindings.
     * @param location Call site to attach to failures.
     * @return Success, or details of the SQLite reset error.
     */
    [[nodiscard]] Result<void> reset(std::source_location location = std::source_location::current());

    /**
     * @brief Replaces every bound parameter value with SQL NULL.
     * @param location Call site to attach to failures.
     * @return Success, or details of the SQLite clear-bindings error.
     */
    [[nodiscard]] Result<void> clearBindings(std::source_location location = std::source_location::current());

    /**
     * @brief Returns the underlying prepared-statement handle.
     * @return A borrowed handle valid until this object is destroyed, moved
     * from, or move-assigned.
     */
    [[nodiscard]] sqlite3_stmt* nativeHandle() noexcept
    {
        return statement_.get();
    }

private:
    friend class Database;
    template <typename>
    friend class Query;

    explicit Statement(sqlite3_stmt* statement, std::source_location location = {}) noexcept
        : statement_(statement)
        , db_(statement ? sqlite3_db_handle(statement) : nullptr)
        , location_(location)
        , parameterCount_(statement ? sqlite3_bind_parameter_count(statement) : 0)
        , columnCount_(statement ? sqlite3_column_count(statement) : 0)
    {}

    template <typename T>
    [[nodiscard]] Result<void> bindValue(int index, T&& value, detail::CallSite site)
    {
        using value_type = adapter_value_t<T>;
        auto result = sqlite_adapter<value_type>::bind(statement_.get(), index, std::forward<T>(value));
        if (!result)
        {
            return std::unexpected(detail::bindAdapterError(statement_.get(),
                                                            std::move(result.error()),
                                                            index,
                                                            utils::typeName<raw_value_t<T>>(),
                                                            site));
        }
        return {};
    }

    [[nodiscard]] Result<int> parameterIndex(std::string_view name, detail::CallSite site) const;

    template <typename... Args>
    [[nodiscard]] Result<void> bindAll(detail::CallSite site, Args&&... args)
    {
        auto result = validateParameterCount(sizeof...(Args), site);
        if (!result) return result;

        if constexpr (sizeof...(Args) > 0)
        {
            constexpr bool NAMED = (named_argument<Args> && ...);
            std::array<bool, NAMED ? sizeof...(Args) : 0> seen{};
            int position = 1;
            auto bindOne = [&](auto&& argument) -> bool
            {
                if constexpr (NAMED)
                {
                    auto index = parameterIndex(argument.name, site);
                    if (!index)
                    {
                        result = std::unexpected(std::move(index.error()));
                        return false;
                    }
                    // The count check makes every resolved SQLite index fit in seen.
                    if (std::exchange(seen[*index - 1], true))
                    {
                        const char* sql = sqlite3_sql(statement_.get());
                        ErrorContext context = site.toContext(Operation::bind, sql ? sql : "");
                        context.parameter = *index;
                        context.parameterName = argument.name;
                        result = std::unexpected(Error{ErrorData{
                            .kind = ErrorKind::duplicateParameter,
                            .message = "SQL parameter '" + std::string(argument.name) + "' was supplied more than once",
                            .context = std::move(context),
                        }});
                        return false;
                    }
                    result = bindValue(*index, argument.value, site);
                }
                else
                {
                    result = bindValue(position++, std::forward<decltype(argument)>(argument), site);
                }
                return static_cast<bool>(result);
            };

            (void)(bindOne(std::forward<Args>(args)) && ...);
        }
        return result;
    }

    [[nodiscard]] Result<void> validateParameterCount( std::size_t supplied, detail::CallSite site) const
    {
        if (supplied == static_cast<std::size_t>(parameterCount_)) [[likely]] return {};
        return std::unexpected(parameterCountError(supplied, site));
    }

    [[nodiscard]] Error parameterCountError(
        std::size_t supplied,
        detail::CallSite site) const;

    [[nodiscard]] Result<std::int64_t> stepExecute(detail::CallSite site, bool resetAfter);

    detail::StatementHandle statement_{};
    sqlite3* db_{};
    std::source_location location_{};
    int parameterCount_{0};
    int columnCount_{0};
};

/**
 * @brief Reusable prepared query with pre-validated reflected column mapping.
 * @details May outlive its Database wrapper: SQLite defers closing the connection
 * until outstanding statements are finalized. Obtain one via `Database::prepare<T>()`.
 * @tparam T Public aggregate row type with readable, writable fields.
 */
template <typename T>
class Query
{
public:
    /** @brief Prepared queries cannot be copied. */
    Query(const Query&) = delete;

    /** @brief Prepared queries cannot be copy-assigned. */
    Query& operator=(const Query&) = delete;

    /**
     * @brief Transfers ownership of the prepared query.
     * @param other Query to move from; it is left without a handle.
     */
    Query(Query&& other) noexcept = default;

    /**
     * @brief Replaces this query with another prepared query.
     * @param other Query to move from; it is left without a handle.
     * @return This object.
     */
    Query& operator=(Query&& other) noexcept = default;

    /** @brief Finalizes the underlying SQLite statement. */
    ~Query() = default;

    /**
     * @brief Executes the prepared query and decodes all matching rows.
     * @tparam Args Parameter value types; positional and named arguments cannot mix.
     * @param args Values to bind to the statement parameters.
     * @return All decoded rows, or the first binding, execution, or decoding error.
     */
    template <typename... Args>
    [[nodiscard]] Result<std::vector<T>> fetch(Args&&... args)
    {
        if constexpr (detail::checkArguments<Args...>())
        {
            const detail::CallSite SITE{
                .location = statement_.location_,
                .caller = Operation::fetch,
                .rowType = utils::typeName<T>(),
            };
            sqlite3_reset(statement_.nativeHandle());
            if (auto bound = statement_.bindAll(SITE, std::forward<Args>(args)...); !bound)
                return std::unexpected(std::move(bound.error()));

            return fetchAll(SITE, true);
        }
        return {};
    }

    /**
     * @brief Executes the prepared query and decodes at most one row.
     *
     * Returns `std::nullopt` when no rows match, the decoded row when one row
     * matches, or `ErrorKind::multipleRows` if more than one row is produced.
     *
     * @tparam Args Parameter value types; positional and named arguments cannot mix.
     * @param args Values to bind to the statement parameters.
     * @return The single decoded row, `std::nullopt`, or an error.
     */
    template <typename... Args>
    [[nodiscard]] Result<std::optional<T>> fetchOne(Args&&... args)
    {
        if constexpr (detail::checkArguments<Args...>())
        {
            const detail::CallSite SITE{
                .location = statement_.location_,
                .caller = Operation::fetchOne,
                .rowType = utils::typeName<T>(),
            };
            sqlite3_reset(statement_.nativeHandle());
            if (auto bound = statement_.bindAll(SITE, std::forward<Args>(args)...); !bound)
                return std::unexpected(std::move(bound.error()));

            return fetchSingle(SITE, true);
        }
        return {};
    }

    /**
     * @brief Returns the underlying prepared-statement handle.
     * @return A borrowed handle valid until this object is destroyed, moved
     * from, or move-assigned.
     */
    [[nodiscard]] sqlite3_stmt* nativeHandle() noexcept { return statement_.nativeHandle(); }

private:
    friend class Database;

    Query(Statement statement, detail::RowMapping<T> mapping) noexcept
        : statement_(std::move(statement)), mapping_(std::move(mapping)) { }

    [[nodiscard]] Result<std::vector<T>> fetchAll(detail::CallSite site, bool resetAfter)
    {
        std::vector<T> rows;
        sqlite3_stmt* handle = statement_.nativeHandle();
        std::size_t row = 0;
        while (true)
        {
            const int STEP = sqlite3_step(handle);
            ++row;
            if (STEP == SQLITE_DONE)
            {
                if (resetAfter) sqlite3_reset(handle);
                return rows;
            }
            if (STEP != SQLITE_ROW)
            {
                Error error = detail::rowStepError(handle, STEP, site, row);
                if (resetAfter) sqlite3_reset(handle);
                return std::unexpected(std::move(error));
            }
            if (auto decoded = mapping_.decode(handle, site, row, rows.emplace_back()); !decoded)
            {
                if (resetAfter) sqlite3_reset(handle);
                return std::unexpected(std::move(decoded.error()));
            }
        }
    }

    [[nodiscard]] Result<std::optional<T>> fetchSingle(detail::CallSite site, bool resetAfter)
    {
        sqlite3_stmt* handle = statement_.nativeHandle();
        const int FIRST = sqlite3_step(handle);
        if (FIRST == SQLITE_DONE)
        {
            if (resetAfter) sqlite3_reset(handle);
            return std::nullopt;
        }
        if (FIRST != SQLITE_ROW)
        {
            Error error = detail::rowStepError(handle, FIRST, site, 1);
            if (resetAfter) sqlite3_reset(handle);
            return std::unexpected(std::move(error));
        }

        Result<std::optional<T>> result{std::in_place, std::in_place};
        if (auto decoded = mapping_.decode(handle, site, 1, **result); !decoded)
        {
            if (resetAfter) sqlite3_reset(handle);
            return std::unexpected(std::move(decoded.error()));
        }

        const int SECOND = sqlite3_step(handle);
        if (SECOND == SQLITE_DONE)
        {
            if (resetAfter) sqlite3_reset(handle);
            return result;
        }
        if (SECOND == SQLITE_ROW)
        {
            Error error = detail::multipleRowsError(handle, site);
            if (resetAfter) sqlite3_reset(handle);
            return std::unexpected(std::move(error));
        }
        Error error = detail::rowStepError(handle, SECOND, site, 2);
        if (resetAfter) sqlite3_reset(handle);
        return std::unexpected(std::move(error));
    }

    Statement statement_;
    detail::RowMapping<T> mapping_;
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

/** @brief Options controlling how a SQLite database connection is opened. */
struct OpenOptions
{
    bool readOnly = false;   ///< Open in read-only mode (implies create = false).
    bool create = true;      ///< Create the file if absent (ignored when readOnly is true).
    bool serialized = false; ///< Use SQLITE_OPEN_FULLMUTEX instead of SQLITE_OPEN_NOMUTEX.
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
    Database(Database&& other) noexcept = default;

    /**
     * @brief Replaces this connection with one owned by another object.
     * @param other Connection to move from; it is left without a handle.
     * @return This object.
     */
    Database& operator=(Database&& other) noexcept = default;

    /** @brief Closes the owned SQLite connection. */
    ~Database() = default;

    /**
     * @brief Opens or creates a SQLite database.
     *
     * By default opens read-write with `SQLITE_OPEN_NOMUTEX` (multi-thread mode):
     * separate `Database` connections may be used concurrently from different
     * threads, while a single connection and its statements must not be shared
     * concurrently without external synchronization. Set `options.serialized = true`
     * to enable SQLite's connection-level mutex (`SQLITE_OPEN_FULLMUTEX`).
     *
     * @param path Filesystem path accepted by SQLite.
     * @param options Access and threading options.
     * @param location Call site to attach to failures.
     * @return The owning database object, or details of the SQLite open error.
     */
    [[nodiscard]]
    static Result<Database> open(
        std::string_view path,
        OpenOptions options = {},
        std::source_location location = std::source_location::current());

    /**
     * @brief Compiles one reusable SQLite statement (`SQLITE_PREPARE_PERSISTENT`).
     *
     * Empty SQL and additional executable statements are rejected. Trailing
     * whitespace and comments are allowed.
     *
     * @param sql SQL text to prepare.
     * @param location Call site to attach to failures.
     * @return An owning prepared statement, or details of the SQLite prepare error.
     */
    [[nodiscard]] Result<Statement> prepare(
        std::string_view sql,
        std::source_location location = std::source_location::current());

    /**
     * @brief Compiles one reusable typed query with upfront column mapping.
     *
     * Prepares with `SQLITE_PREPARE_PERSISTENT` and validates the reflected field
     * mapping once before returning. Call `Query::fetch()` or `Query::fetchOne()`
     * to execute repeatedly without re-preparing or re-mapping.
     *
     * @tparam T Public aggregate result type with readable, writable fields.
     * @param sql One SQL statement with result columns, including RETURNING.
     * @return An owning reusable Query<T>, or a prepare or column-mapping error.
     */
    template <typename T>
    [[nodiscard]] Result<Query<T>> prepare(Sql sql)
    {
        if constexpr (detail::checkRowType<T>())
        {
            const detail::CallSite SITE{
                .location = sql.location,
                .caller = Operation::prepare,
                .rowType = utils::typeName<T>(),
            };
            auto statement = prepareStatement(sql.text, SQLITE_PREPARE_PERSISTENT, SITE);
            if (!statement) return std::unexpected(std::move(statement.error()));

            detail::RowMapping<T> mapping{};
            auto mapped = mapping.map(statement->nativeHandle(), SITE, sql.text);
            if (!mapped) return std::unexpected(std::move(mapped.error()));

            return Query<T>{std::move(*statement), std::move(mapping)};
        }
        return std::unexpected(Error{});
    }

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
        if constexpr (detail::checkArguments<Args...>())
        {
            const detail::CallSite SITE{.location = sql.location, .caller = Operation::execute};
            return prepareAndBind(SITE, sql.text, std::forward<Args>(args)...)
                .and_then([&](Statement statement) { return statement.stepExecute(SITE, false); });
        }
        return {};
    }

    /** @brief A move-only range over one execution of a typed query. */
    template <typename T>
    class RowStream
    {
    public:
        /** @brief Input iterator over the current row or a terminal error. */
        class Iterator
        {
        public:
            /** @brief Single-pass input iterator category. */
            using iterator_concept = std::input_iterator_tag;
            /** @brief A decoded row or an error. */
            using value_type = Result<T>;
            /** @brief Signed iterator difference type. */
            using difference_type = std::ptrdiff_t;

            /** @brief Returns the current item, valid until the stream advances. */
            Result<T>& operator*() const { return *stream_->current_; }

            /** @brief Advances to the next item or to the end of the stream. */
            Iterator& operator++()
            {
                stream_->advance();
                return *this;
            }
            /** @brief Advances without preserving the previous item. */
            void operator++(int) { ++*this; }

            /** @brief Checks whether the stream has ended. */
            bool operator==(std::default_sentinel_t) const { return !stream_->current_; }

        private:
            friend class RowStream;

            explicit Iterator(RowStream& stream) : stream_(&stream) {}

            RowStream* stream_;
        };

        /** @brief Starts the query or returns an iterator to its current position. */
        Iterator begin()
        {
            if (!current_) advance();
            return Iterator{*this};
        }

        /** @brief Returns the sentinel for the end of the stream. */
        std::default_sentinel_t end() const noexcept { return {}; }

    private:
        friend class Database;

        RowStream(Statement statement, detail::RowMapping<T> mapping, std::source_location location)
            : statement_(std::move(statement)), mapping_(std::move(mapping)), location_(location) { }

        void advance()
        {
            current_.reset();
            sqlite3_stmt* handle = statement_.nativeHandle();
            if (!handle) return;

            const detail::CallSite SITE{
                .location = location_,
                .caller = Operation::stream,
                .rowType = utils::typeName<T>(),
            };
            const int STEP = sqlite3_step(handle);
            ++row_;
            if (STEP == SQLITE_ROW)
            {
                auto& value = current_.emplace(std::in_place);
                if (auto decoded = mapping_.decode(handle, SITE, row_, *value); !decoded)
                {
                    current_.emplace(std::unexpected(std::move(decoded.error())));
                    statement_.statement_.reset();
                }
                return;
            }
            if (STEP != SQLITE_DONE)
            {
                current_.emplace(std::unexpected(detail::rowStepError(handle, STEP, SITE, row_)));
            }
            statement_.statement_.reset();
        }

        Statement statement_;
        detail::RowMapping<T> mapping_;
        std::source_location location_;
        std::size_t row_{0};
        std::optional<Result<T>> current_;
    };

    /**
     * @brief Prepares a query and binds positional or named arguments.
     *
     * The returned statement has not been stepped. Call Statement::step() to
     * iterate over its rows.
     * All parameters must be covered. Prefer ordinary `?` placeholders for
     * positional binding; sparse numbered placeholders use SQLite's index-based
     * count. Named arguments may include `:`, `@`, or `$`; use the full prefix
     * to disambiguate parameters with the same text and different prefixes.
     *
     * @tparam Args Parameter value types.
     * @param sql SQL text containing parameters.
     * @param args Values to bind to those parameters.
     * @return The prepared statement, or details of a prepare or bind error.
     */
    template <typename... Args>
    [[nodiscard]] Result<Statement> query(Sql sql, Args&&... args)
    {
        if constexpr (detail::checkArguments<Args...>())
        {
            return prepareAndBind(
                {.location = sql.location, .caller = Operation::query},
                sql.text,
                std::forward<Args>(args)...);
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
     * @see execute, fetchOne, prepare, query
     */
    template <typename T, typename... Args>
    [[nodiscard]] Result<std::vector<T>> fetch(Sql sql, Args&&... args)
    {
        if constexpr (detail::checkRowType<T>() & detail::checkArguments<Args...>())
        {
            const detail::CallSite SITE{
                .location = sql.location,
                .caller = Operation::fetch,
                .rowType = utils::typeName<T>(),
            };
            auto prepared = prepareOneShot<T>(SITE, sql.text, std::forward<Args>(args)...);
            if (!prepared) return std::unexpected(std::move(prepared.error()));
            return prepared->fetchAll(SITE, false);
        }
        return {};
    }

    /**
     * @brief Reads at most one row into an owning struct, matching column names to fields.
     *
     * Returns `std::nullopt` when no rows match, the decoded row when one row
     * matches, or `ErrorKind::multipleRows` if more than one row is produced.
     * Uses the same compile-time checks and upfront column mapping as `fetch<T>()`.
     *
     * @tparam T Public aggregate result type with readable, writable fields.
     * @tparam Args Bound argument types; positional and named values cannot mix.
     * @param sql One SQL statement with result columns, including RETURNING.
     * @param args Values to bind through SQLite's binding API.
     * @return The single decoded row, `std::nullopt`, or an error.
     * @see fetch, prepare
     */
    template <typename T, typename... Args>
    [[nodiscard]] Result<std::optional<T>> fetchOne(Sql sql, Args&&... args)
    {
        if constexpr (detail::checkRowType<T>() & detail::checkArguments<Args...>())
        {
            const detail::CallSite SITE{
                .location = sql.location,
                .caller = Operation::fetchOne,
                .rowType = utils::typeName<T>(),
            };
            auto prepared = prepareOneShot<T>(SITE, sql.text, std::forward<Args>(args)...);
            if (!prepared) return std::unexpected(std::move(prepared.error()));
            return prepared->fetchSingle(SITE, false);
        }
        return {};
    }

    /**
     * @brief Reads matching rows one at a time, using the same mapping as fetch().
     *
     * Preparation, binding, and mapping happen before this call returns.
     * The move-only range owns the statement and can be iterated only once.
     * Keep the database open and the result schema stable while using the range.
     * Advancing the iterator invalidates references to the current item; move
     * the value out to retain it. Moving or destroying the range invalidates
     * its iterators and references.
     * The first step or decode error is yielded once and ends the range.
     * Stopping early or encountering an error does not roll back writes.
     * @return Result<RowStream<T>> with the range or a setup error.
     * @see fetch, query
     */
    template <typename T, typename... Args>
    [[nodiscard]] Result<RowStream<T>> stream(Sql sql, Args&&... args)
    {
        if constexpr (detail::checkRowType<T>() & detail::checkArguments<Args...>())
        {
            const detail::CallSite SITE{
                .location = sql.location,
                .caller = Operation::stream,
                .rowType = utils::typeName<T>(),
            };
            return prepareOneShot<T>(SITE, sql.text, std::forward<Args>(args)...)
                .transform([&](Query<T>&& prepared)
                {
                    return RowStream<T>{
                        std::move(prepared.statement_),
                        std::move(prepared.mapping_),
                        sql.location,
                    };
                });
        }
        return std::unexpected(Error{});
    }

    /**
     * @brief Returns the underlying SQLite connection handle.
     * @return A borrowed handle valid until this object is destroyed, moved
     * from, or move-assigned.
     */
    [[nodiscard]] sqlite3* nativeHandle() noexcept { return handle_.get(); }

private:
    [[nodiscard]] Result<Statement> prepareStatement(
        std::string_view sql,
        unsigned int prepareFlags,
        detail::CallSite site);

    template <typename... Args>
    [[nodiscard]] Result<Statement>
    prepareAndBind(detail::CallSite site, std::string_view sql, Args&&... args)
    {
        return prepareStatement(sql, 0, site).and_then([&](Statement statement) -> Result<Statement>
        {
            return statement.bindAll(site, std::forward<Args>(args)...)
                .transform([&] { return std::move(statement); });
        });
    }

    template <typename T, typename... Args>
    [[nodiscard]] Result<Query<T>>
    prepareOneShot(detail::CallSite site, std::string_view sql, Args&&... args)
    {
        auto statement = prepareAndBind(site, sql, std::forward<Args>(args)...);
        if (!statement) return std::unexpected(std::move(statement.error()));

        detail::RowMapping<T> mapping{};
        auto mapped = mapping.map(statement->nativeHandle(), site, sql);
        if (!mapped) return std::unexpected(std::move(mapped.error()));

        return Query<T>{std::move(*statement), std::move(mapping)};
    }

    /**
     * @brief Takes ownership of an existing SQLite connection handle.
     * @param handle Non-null handle to own.
     */
    explicit Database(detail::DatabaseHandle handle) noexcept : handle_(std::move(handle)) {}

    detail::DatabaseHandle handle_{};
};

} // namespace sqlpp

////////////////////////////////
//~ yk: Error formatting implementations

namespace sqlpp
{

inline std::string_view
toString(Operation operation) noexcept
{
    switch (operation)
    {
    case Operation::open:           return "open";
    case Operation::prepare:        return "prepare";
    case Operation::bind:           return "bind";
    case Operation::execute:        return "execute";
    case Operation::step:           return "step";
    case Operation::reset:          return "reset";
    case Operation::clearBindings: return "clear bindings";
    case Operation::read:           return "read";
    case Operation::query:
        return "query";
    case Operation::fetch:        return "fetch";
    case Operation::fetchOne:     return "fetchOne";
    case Operation::stream:       return "stream";
    case Operation::map:          return "mapping";
    case Operation::unknown:      return "operation";
    }

    return "operation";
}

inline std::string_view
toString(ErrorKind kind) noexcept
{
    switch (kind)
    {
    case ErrorKind::sqliteFailure:             return "SQLite failure";
    case ErrorKind::adapterConversion:         return "adapter conversion";
    case ErrorKind::unknownParameter:          return "unknown parameter";
    case ErrorKind::duplicateParameter:        return "duplicate parameter";
    case ErrorKind::parameterCountMismatch:    return "parameter count mismatch";
    case ErrorKind::columnOutOfRange:          return "column out of range";
    case ErrorKind::noCurrentRow:              return "no current row";
    case ErrorKind::unexpectedNull:            return "unexpected NULL";
    case ErrorKind::sqlTooLarge:               return "SQL too large";
    case ErrorKind::noStatement:               return "no statement";
    case ErrorKind::multipleStatements:        return "multiple statements";
    case ErrorKind::resultRowsNotAllowed:      return "result rows not allowed";
    case ErrorKind::resultRowsRequired:        return "result rows required";
    case ErrorKind::missingColumn:             return "missing column";
    case ErrorKind::duplicateColumn:           return "duplicate column";
    case ErrorKind::multipleRows:              return "multiple rows";
    }

    return "unknown error";
}

/** @brief Formats all available diagnostic fields for display. */
inline std::string
Error::toString() const
{
    const auto& ctx = this->context();
    const auto CALLER = ctx.caller == Operation::unknown ? ctx.operation : ctx.caller;
    std::string output;
    auto out = std::back_inserter(output);

    std::format_to(out, "sqlpp: {}", sqlpp::toString(CALLER));
    if ((CALLER == Operation::fetch || CALLER == Operation::fetchOne ||
         CALLER == Operation::stream || CALLER == Operation::prepare) &&
        !ctx.rowType.empty())
        std::format_to(out, "<{}>", ctx.rowType);
    output += " failed";
    if (CALLER != ctx.operation)
        std::format_to(out, " during {}", sqlpp::toString(ctx.operation));
    std::format_to(out, ": {}\nKind: {}", this->message(), sqlpp::toString(this->kind()));

    if (ctx.row)
        std::format_to(out,
                       "\n{}: {} (one-based)",
                       ctx.operation == Operation::step ? "Attempted result row" : "Result row",
                       *ctx.row);
    if (!ctx.field.empty())
        std::format_to(
            out, "\nField: {}{}{}", ctx.rowType, ctx.rowType.empty() ? "" : "::", ctx.field);
    if (!ctx.cppType.empty()) std::format_to(out, "\nC++ type: {}", ctx.cppType);
    if (this->kind() == ErrorKind::sqliteFailure && this->sqliteCode())
        std::format_to(
            out, "\nSQLite code: {} ({})", *this->sqliteCode(), sqlite3_errstr(*this->sqliteCode()));
    if (*ctx.location.file_name() != '\0')
        std::format_to(out, "\nLocation: {}:{}", ctx.location.file_name(), ctx.location.line());
    if (!ctx.sql.empty()) std::format_to(out, "\nSQL: {}", ctx.sql);
    if (ctx.column)
    {
        output += "\nColumn: ";
        if (!ctx.columnName.empty()) std::format_to(out, "\"{}\" ", ctx.columnName);
        std::format_to(out, "index {} (zero-based)", *ctx.column);
    }
    if (ctx.parameter)
    {
        std::format_to(out, "\nParameter: {} (one-based)", *ctx.parameter);
        if (!ctx.parameterName.empty()) std::format_to(out, " \"{}\"", ctx.parameterName);
    }
    else if (!ctx.parameterName.empty())
        std::format_to(out, "\nParameter: \"{}\"", ctx.parameterName);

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

inline int
Statement::parameterCount() const noexcept
{
    return parameterCount_;
}

inline Result<bool>
Statement::step(std::source_location location)
{
    const int RESULT = sqlite3_step(statement_.get());
    if (RESULT == SQLITE_ROW) return true;
    if (RESULT == SQLITE_DONE) return false;
    return std::unexpected(
        detail::statementError(statement_.get(), RESULT, Operation::step, {.location = location}));
}

inline Result<void>
Statement::reset(std::source_location location)
{
    const int RESULT = sqlite3_reset(statement_.get());
    if (RESULT != SQLITE_OK)
        return std::unexpected(detail::statementError(
            statement_.get(), RESULT, Operation::reset, {.location = location}));
    return {};
}

inline Result<void>
Statement::clearBindings(std::source_location location)
{
    const int RESULT = sqlite3_clear_bindings(statement_.get());
    if (RESULT != SQLITE_OK)
        return std::unexpected(detail::statementError(
            statement_.get(), RESULT, Operation::clearBindings, {.location = location}));
    return {};
}

inline Result<int>
Statement::parameterIndex(std::string_view name, detail::CallSite site) const
{
    const bool HAS_PREFIX =
        !name.empty() && (name.front() == ':' || name.front() == '@' || name.front() == '$');
    const std::size_t SIZE = name.size() + (HAS_PREFIX ? 0 : 1);

    int index = 0;
    if (SIZE < 128)
    {
        char buffer[128];
        char* out = buffer;
        if (!HAS_PREFIX) *out++ = ':';
        if (!name.empty()) std::copy_n(name.data(), name.size(), out);
        out[name.size()] = '\0';
        index = sqlite3_bind_parameter_index(statement_.get(), buffer);
    }
    else
    {
        std::string parameter;
        parameter.reserve(SIZE);
        if (!HAS_PREFIX) parameter.push_back(':');
        parameter.append(name);
        index = sqlite3_bind_parameter_index(statement_.get(), parameter.c_str());
    }

    if (index == 0)
    {
        std::string parameter;
        parameter.reserve(SIZE);
        if (!HAS_PREFIX) parameter.push_back(':');
        parameter.append(name);

        const char* sql = sqlite3_sql(statement_.get());
        ErrorContext context = site.toContext(Operation::bind, sql ? sql : "");
        context.parameterName = parameter;
        return std::unexpected(Error{ErrorData{
            .kind = ErrorKind::unknownParameter,
            .message = "Unknown SQL parameter '" + parameter + "'",
            .context = std::move(context),
        }});
    }
    return index;
}

[[gnu::cold, gnu::noinline]] inline Error
Statement::parameterCountError(std::size_t supplied, detail::CallSite site) const
{
    const auto EXPECTED = static_cast<std::size_t>(parameterCount_);
    const char* sql = sqlite3_sql(statement_.get());
    return ErrorData{
        .kind = ErrorKind::parameterCountMismatch,
        .message = std::format("Expected {} SQL {}, but received {}",
                               EXPECTED,
                               EXPECTED == 1 ? "parameter" : "parameters",
                               supplied),
        .context = site.toContext(Operation::bind, sql ? sql : ""),
    };
}

inline Result<std::int64_t>
Statement::stepExecute(detail::CallSite site, bool resetAfter)
{
    sqlite3_stmt* handle = statement_.get();
    if (columnCount_ != 0) [[unlikely]]
    {
        const char* sql = sqlite3_sql(handle);
        return std::unexpected(Error{ErrorData{
            .kind = ErrorKind::resultRowsNotAllowed,
            .message = "execute() cannot be used with a statement that "
                       "produces rows; use fetch<T>()",
            .context = site.toContext(Operation::execute, sql ? sql : ""),
        }});
    }

    const int STEP = sqlite3_step(handle);
    if (STEP == SQLITE_DONE)
    {
        const std::int64_t CHANGES = sqlite3_changes64(db_);
        if (resetAfter) sqlite3_reset(handle);
        return CHANGES;
    }
    if (STEP == SQLITE_ROW)
    {
        const char* sql = sqlite3_sql(handle);
        if (resetAfter) sqlite3_reset(handle);
        return std::unexpected(Error{ErrorData{
            .kind = ErrorKind::resultRowsNotAllowed,
            .message = "execute() unexpectedly produced a row; use fetch<T>()",
            .context = site.toContext(Operation::execute, sql ? sql : ""),
        }});
    }

    Error error = detail::statementError(handle, STEP, Operation::step, site);
    if (resetAfter) sqlite3_reset(handle);
    return std::unexpected(std::move(error));
}

inline Result<RowView>
Statement::currentRow(std::source_location location) const
{
    if (sqlite3_data_count(statement_.get()) == 0)
    {
        const char* sql = sqlite3_sql(statement_.get());
        return std::unexpected(Error{ErrorData{
            .kind = ErrorKind::noCurrentRow,
            .message = "No current row is available; call step() and check "
                       "that it returned true",
            .context =
                {
                    .operation = Operation::read,
                    .sql = sql ? sql : "",
                    .location = location,
                },
        }});
    }

    return RowView{statement_.get()};
}

} // namespace sqlpp

////////////////////////////////
//~ yk: Database implementations

namespace sqlpp
{

inline Result<Database>
Database::open(std::string_view path, OpenOptions options, std::source_location location)
{
    int flags = options.readOnly
                    ? SQLITE_OPEN_READONLY
                    : (SQLITE_OPEN_READWRITE | (options.create ? SQLITE_OPEN_CREATE : 0));
    flags |= options.serialized ? SQLITE_OPEN_FULLMUTEX : SQLITE_OPEN_NOMUTEX;

    sqlite3* raw = nullptr;
    const std::string NULL_TERMINATED_PATH{path};
    const int RESULT = sqlite3_open_v2(NULL_TERMINATED_PATH.c_str(), &raw, flags, nullptr);
    detail::DatabaseHandle handle{raw};

    if (RESULT != SQLITE_OK)
        return std::unexpected(
            detail::sqliteError(handle.get(), RESULT, Operation::open, {.location = location}));

    return Database{std::move(handle)};
}

inline Result<Statement>
Database::prepare(std::string_view sql, std::source_location location)
{
    return prepareStatement(
        sql, SQLITE_PREPARE_PERSISTENT, {.location = location, .caller = Operation::prepare});
}

inline Result<Statement>
Database::prepareStatement(std::string_view sql, unsigned int prepareFlags, detail::CallSite site)
{
    if (sql.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        return std::unexpected(Error{ErrorData{
            .kind = ErrorKind::sqlTooLarge,
            .message = "SQL text is too large to prepare",
            .context = site.toContext(Operation::prepare, sql),
        }});
    }

    sqlite3_stmt* raw = nullptr;
    const char* tail = nullptr;
    const int RESULT = sqlite3_prepare_v3(
        handle_.get(), sql.data(), static_cast<int>(sql.size()), prepareFlags, &raw, &tail);

    if (RESULT != SQLITE_OK)
        return std::unexpected(
            detail::sqliteError(handle_.get(), RESULT, Operation::prepare, site, sql));

    if (!raw)
    {
        return std::unexpected(Error{ErrorData{
            .kind = ErrorKind::noStatement,
            .message = "SQL contains no executable statement",
            .context = site.toContext(Operation::prepare, sql),
        }});
    }

    Statement prepared{raw, site.location};
    const char* end = sql.data() + sql.size();
    while (tail < end && (*tail == ' ' || *tail == '\t' || *tail == '\n' ||
                          *tail == '\r' || *tail == '\f' || *tail == '\v'))
    {
        ++tail;
    }
    if (tail == end) return prepared;

    sqlite3_stmt* trailingRaw = nullptr;
    const int TRAILING_RESULT = sqlite3_prepare_v3(
        handle_.get(), tail, static_cast<int>(end - tail), 0, &trailingRaw, nullptr);
    detail::StatementHandle trailing{trailingRaw};

    if (TRAILING_RESULT != SQLITE_OK)
        return std::unexpected(
            detail::sqliteError(handle_.get(), TRAILING_RESULT, Operation::prepare, site, sql));

    if (trailing)
    {
        return std::unexpected(Error{ErrorData{
            .kind = ErrorKind::multipleStatements,
            .message = "Expected exactly one SQL statement",
            .context = site.toContext(Operation::prepare, sql),
        }});
    }

    return prepared;
}

} // namespace sqlpp

#endif // __cpp_impl_reflection

#endif // SQLPP_HPP
