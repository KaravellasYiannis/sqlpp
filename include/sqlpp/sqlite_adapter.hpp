#pragma once

#include <cmath>
#include <expected>
#include <format>
#include <sqlite3.h>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
/** @brief get the typename as text form */
template <typename T>
constexpr std::string_view
type_name()
{
    if constexpr (std::same_as<T, char>)                    return "char";
    else if constexpr (std::same_as<T, signed char>)        return "signed char";
    else if constexpr (std::same_as<T, unsigned char>)      return "unsigned char";
    else if constexpr (std::same_as<T, short>)              return "short";
    else if constexpr (std::same_as<T, unsigned short>)     return "unsigned short";
    else if constexpr (std::same_as<T, int>)                return "int";
    else if constexpr (std::same_as<T, unsigned int>)       return "unsigned int";
    else if constexpr (std::same_as<T, long>)               return "long";
    else if constexpr (std::same_as<T, unsigned long>)      return "unsigned long";
    else if constexpr (std::same_as<T, long long>)          return "long long";
    else if constexpr (std::same_as<T, unsigned long long>) return "unsigned long long";
    else                                                    return "unknown integer type";
}
} // namespace

namespace sqlpp
{

/** @brief enum for error source identification */
enum class AdapterErrorSource
{
    sqlite,
    conversion,
};

/** @brief Adapter Error representation */
struct AdapterError
{
    AdapterErrorSource source{};
    int code{};
    std::string message{};

    static AdapterError sqlite_failure(int code)
    {
        return {
            .source = AdapterErrorSource::sqlite,
            .code = code,
            .message = {},
        };
    }
    static AdapterError conversion_failure(int code, std::string message)
    {
        return {
            .source = AdapterErrorSource::conversion,
            .code = code,
            .message = std::move(message),
        };
    }
};

template <typename T>
using AdapterResult = std::expected<T, AdapterError>;

inline AdapterResult<void> sqlite_result(int code) noexcept
{
    if (code == SQLITE_OK)
        return {};

    return std::unexpected(
        AdapterError::sqlite_failure(code));
}

/**
 * @brief Customization point for binding and reading C++ values.
 *
 * A specialization may provide bind(), read(), or both. The bindable and
 * readable concepts expose only operations supplied by the specialization.
 */
template <typename T>
struct sqlite_adapter;

template<>
struct sqlite_adapter<std::nullptr_t>
{
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, std::nullptr_t) noexcept
    {
        return sqlite_result(sqlite3_bind_null(statement, index));
    }
};

template<std::integral T>
requires (!std::same_as<T, bool>)
struct sqlite_adapter<T>
{
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, T value)
    {
        if (!std::in_range<std::int64_t>(value))
        {
            return std::unexpected(AdapterError::conversion_failure(
                SQLITE_TOOBIG,
                std::format("Value is outside the SQLite integer range of {}",
                            type_name<T>())));
        }

        return sqlite_result(sqlite3_bind_int64(
            statement, index, static_cast<std::int64_t>(value)));
    }

    static AdapterResult<T> read(sqlite3_stmt* statement, int column)
    {
        const std::int64_t value = sqlite3_column_int64(statement, column);

        if (!std::in_range<T>(value))
        {
            return std::unexpected(AdapterError::conversion_failure(
                SQLITE_MISMATCH,
                std::format("Sqlite integer is outside the range of {}",
                            type_name<T>())));
        }

        return static_cast<T>(value);
    }
};

template <std::floating_point T>
struct sqlite_adapter<T>
{
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, T value) noexcept
    {
        return sqlite_result(sqlite3_bind_double(statement, index, static_cast<double>(value)));
    }

    static AdapterResult<T> read(sqlite3_stmt* statement, int column)
    {
        const double value = sqlite3_column_double(statement, column);
        if (std::isfinite(value))
        {
            const auto extended = static_cast<long double>(value);
            const auto minimun = static_cast<long double>(std::numeric_limits<T>::lowest());
            const auto maximum = static_cast<long double>(std::numeric_limits<T>::max());

            if (extended < minimun || extended > maximum)
            {
                return std::unexpected(AdapterError::conversion_failure(
                    SQLITE_MISMATCH,
                    std::format("SQLite real is outside the target floating-point range: {}",
                                type_name<T>())));
            }
        }

        return static_cast<T>(value);
    }
};

template<>
struct sqlite_adapter<std::string_view>
{
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, std::string_view value)
    {
        const char* data = value.empty() ? "" : value.data();

        return sqlite_result(sqlite3_bind_text64(
            statement, index, data, static_cast<sqlite3_uint64>(value.size()),
            SQLITE_TRANSIENT, SQLITE_UTF8));
    }
};

template<>
struct sqlite_adapter<bool>
{
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, bool value) noexcept
    {
        return sqlite_result(sqlite3_bind_int(statement, index, value ? 1 : 0));
    }

    static AdapterResult<bool> read(sqlite3_stmt* statement, int column) noexcept
    {
        return sqlite3_column_int(statement, column) != 0;
    }
};

template<>
struct sqlite_adapter<std::string>
{
    static AdapterResult<std::string> read(sqlite3_stmt* statement, int column)
    {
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

template<>
struct sqlite_adapter<Blob>
{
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

    static AdapterResult<Blob> read(sqlite3_stmt* statement, int column)
    {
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

template<typename T>
using raw_value_t = std::remove_cvref_t<T>;

template<typename T>
inline constexpr bool is_character_array_v =
    std::is_array_v<std::remove_reference_t<T>>
    && std::same_as<
        std::remove_cv_t<
            std::remove_extent_t<std::remove_reference_t<T>>>,
        char>;

template<typename T>
concept text_bindable =
    std::same_as<raw_value_t<T>, std::string>
    || std::same_as<raw_value_t<T>, std::string_view>
    || is_character_array_v<T>;

template<typename T>
consteval auto adapter_value_type()
{
    if constexpr (text_bindable<T>)
    {
        return std::type_identity<std::string_view>{};
    }
    else if constexpr (std::same_as<raw_value_t<T>, bool>)
    {
        return std::type_identity<bool>{};
    }
    else if constexpr (std::signed_integral<raw_value_t<T>>)
    {
        return std::type_identity<std::int64_t>{};
    }
    else if constexpr (std::unsigned_integral<raw_value_t<T>>)
    {
        return std::type_identity<std::uint64_t>{};
    }
    else if constexpr (std::floating_point<raw_value_t<T>>)
    {
        return std::type_identity<double>{};
    }
    else
    {
        return std::type_identity<raw_value_t<T>>{};
    }
}

template <typename T>
using adapter_value_t = typename decltype(adapter_value_type<T>())::type;

template<typename T>
concept bindable = requires(sqlite3_stmt* statement, int index, T&& value)
{
    {
        sqlite_adapter<adapter_value_t<T>>::bind(statement, index, std::forward<T>(value))
    } -> std::same_as<AdapterResult<void>>;
};

template <typename T>
concept readable = requires(sqlite3_stmt* statement, int column)
{
    {
        sqlite_adapter<std::remove_cvref_t<T>>::read(statement, column)
    } -> std::same_as<AdapterResult<std::remove_cvref_t<T>>>;
};

template <typename T>
inline constexpr bool is_optional_v = false;

template <typename T>
inline constexpr bool is_optional_v<std::optional<T>> = true;

template <typename T>
struct sqlite_adapter<std::optional<T>>
{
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

template<>
struct sqlite_adapter<std::nullopt_t>
{
    static AdapterResult<void> bind(sqlite3_stmt* statement, int index, std::nullopt_t) noexcept
    {
        return sqlite_result(sqlite3_bind_null(statement, index));
    }
};

} // namespace sqlpp
