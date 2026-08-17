#pragma once

#include <cstdint>
#include <string_view>
#include <sqlite3.h>
#include <type_traits>
#include <concepts>
#include <limits>
#include <string_view>

namespace sqlpp
{
template <typename T>
struct sqlite_adapter;

template<>
struct sqlite_adapter<std::nullptr_t>
{
    static int bind(sqlite3_stmt* statement, int index, std::nullptr_t) noexcept
    {
        return sqlite3_bind_null(statement, index);
    }
};

template<>
struct sqlite_adapter<std::int32_t>
{
    static int bind(sqlite3_stmt* statement, int index, std::int32_t value) noexcept
    {
        return sqlite3_bind_int(statement, index, value);
    }
};

template<>
struct sqlite_adapter<std::int64_t>
{
    static int bind(sqlite3_stmt* statement, int index, std::int64_t value) noexcept
    {
        return sqlite3_bind_int64(statement, index, value);
    }
};

template<>
struct sqlite_adapter<std::uint64_t>
{
    static int bind(sqlite3_stmt* statement, int index, std::uint64_t value) noexcept
    {
        constexpr auto maximum = static_cast<std::uint64_t>(
            std::numeric_limits<std::int64_t>::max());
        if (value > maximum)
        {
            return SQLITE_TOOBIG;
        }

        return sqlite3_bind_int64(statement, index, static_cast<std::int64_t>(value));
    }
};

template<>
struct sqlite_adapter<double>
{
    static int bind(sqlite3_stmt* statement, int index, double value) noexcept
    {
        return sqlite3_bind_double(statement, index, value);
    }
};

template<>
struct sqlite_adapter<std::string_view>
{
    static int bind(sqlite3_stmt* statement, int index, std::string_view value) noexcept
    {
        return sqlite3_bind_text(
            statement,
            index,
            value.data(),
            static_cast<int>(value.size()),
            SQLITE_TRANSIENT);
    }
};

template<>
struct sqlite_adapter<bool>
{
    static int bind(sqlite3_stmt* statement, int index, bool value) noexcept
    {
        return sqlite3_bind_int(statement, index, value ? 1 : 0);
    }
};

// type trait that normalizes types before selecting and adapter
template<typename T>
using raw_value_t = std::remove_cvref_t<T>;

template<typename T>
auto adapter_value_type()
{
    if constexpr(std::convertible_to<T, std::string_view>)
        return std::type_identity<std::string_view>{};
    else if constexpr(std::same_as<raw_value_t<T>, bool>)
        return std::type_identity<bool>{};
    else if constexpr(std::signed_integral<raw_value_t<T>>)
        return std::type_identity<std::int64_t>{};
    else if constexpr(std::unsigned_integral<raw_value_t<T>>)
        return std::type_identity<std::uint64_t>{};
    else if constexpr(std::floating_point<raw_value_t<T>>)
        return std::type_identity<double>{};
    else
        return std::type_identity<raw_value_t<T>>{};
}

template <typename T>
using adapter_value_t = typename decltype(adapter_value_type<T>())::type;

template<typename T>
concept bindable = requires(sqlite3_stmt* statement, int index, T&& value)
{
    {
        sqlite_adapter<adapter_value_t<T>>::bind(statement, index, std::forward<T>(value))
    } -> std::same_as<int>;
};

} // namespace sqlpp
