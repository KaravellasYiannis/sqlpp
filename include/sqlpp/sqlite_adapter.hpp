#pragma once

#include <cstdint>
#include <string_view>
#include <sqlite3.h>
#include <type_traits>
#include <concepts>
#include <string>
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
template <typename T>
using adapter_value_t = std::conditional_t<
    std::convertible_to<T, std::string_view>,
    std::string_view,
    std::remove_cvref_t<T>>;


template<typename T>
concept bindable = requires(sqlite3_stmt* statement, int index, T&& value)
{
    {
        sqlite_adapter<adapter_value_t<T>>::bind(statement, index, std::forward<T>(value))
    } -> std::same_as<int>;
};

} // namespace sqlpp
