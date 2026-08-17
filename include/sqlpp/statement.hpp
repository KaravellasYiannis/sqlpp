#pragma once

#include "sqlpp/sqlite_adapter.hpp"
#include <sqlpp/error.hpp>

#include <sqlite3.h>

#include <cstdint>
#include <string_view>
#include <utility>

namespace sqlpp
{

template <typename T>
struct NamedArg
{
    std::string_view name;
    const T& value;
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

#define SQLPP_ARG(x) ::sqlpp::arg(#x, x)

template <typename T>
inline constexpr bool is_named_argument_v = false;

template <typename T>
inline constexpr bool is_named_argument_v<NamedArg<T>> = true;

template <typename T>
concept named_argument = is_named_argument_v<std::remove_cvref_t<T>>;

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
     * @brief Binds a generic type into an index
     * @param index Parameter index. 
     * @param value Value to bind.
     * @return Success, or details of an unknown parameter or SQLite bind error.
     */
    template <bindable T>
    [[nodiscard]]
    Result<void> bind(int index, T&& value)
    {
        using value_type = adapter_value_t<T>;
        const int result = sqlite_adapter<value_type>::bind(
            statement_, index, std::forward<T>(value));

        if (result != SQLITE_OK)
        {
            Error error = make_error(result, "bind");
            if (result == SQLITE_TOOBIG)
            {
                error.extended_code = SQLITE_TOOBIG;
                error.message = "Value is too large for an SQLite INTEGER";
            }
            return std::unexpected(std::move(error));
        }

        return {};
    }

    /**
     * Fallback function to a type that is not bindable so we have user friendly messages
     */
    template<typename T>
    requires (!bindable<T>)
    [[nodiscard]]
    Result<void> bind(int, T&&)
    {
        static_assert(
        bindable<T>,
        "\n\n"
        "\n------- SQLPP Compilation Error: -------\n"
        "Unsupported SQL binding type. "
        "Built-in bindable types are:\n"
        " std::nullptr_t\n std::int32_t\n std::int64_t\n "
        "double\n std::string_view.\n"
        "Custom types require a sqlpp::sqlite_adapter<T> specialization.");

        return {};
    }

    /**
     * Fallback function to a type that is not bindable so we have user friendly messages
     */
    template<typename T>
    requires (!bindable<T>)
    [[nodiscard]]
    Result<void> bind(std::string_view, T&&)
    {
        static_assert(
        bindable<T>,
        "\n\n"
        "\n------- SQLPP Compilation Error: -------\n"
        "Unsupported SQL binding type. "
        "Built-in bindable types are:\n"
        " std::nullptr_t\n std::int32_t\n std::int64_t\n "
        "double\n std::string_view.\n"
        "Custom types require a sqlpp::sqlite_adapter<T> specialization.");

        return {};
    }

    template <bindable T>
    [[nodiscard]]
    Result<void> bind(std::string_view name, T&& value)
    {
        auto index = parameter_index(name);
        if (!index)
        {
            return std::unexpected(std::move(index.error()));
        }
        return bind(*index, std::forward<T>(value));
    }

    /**
     * @brief Get how many parameters the sql statement holds
     * @return Count of the parametrs the sql statement holds
     */
    int parameter_count() const noexcept;

    /**
     * @brief Binds a NamedArg using the matching typed bind overload.
     * @tparam T Bound value type.
     * @param argument Parameter name and value to bind.
     * @return Success, or details of the bind error.
     */
    template <typename T>
    [[nodiscard]] Result<void> bind(const NamedArg<T>& argument)
    {
        return bind(argument.name, argument.value);
    }

    /**
     * @brief Advances the statement to its next result.
     * @return `true` when a row is available, `false` when execution has
     * completed, or details of the SQLite step error.
     */
    [[nodiscard]] Result<bool> step();

    /**
     * @brief Rewinds the statement (Reuse existing bindings).
     * @return Success, or details of the SQLite reset error.
     */
    [[nodiscard]] Result<void> reset();

    /**
     * @brief clears all bound values.
     * @return Success, or details of the SQLite clear-bindings error.
     */
    [[nodiscard]] Result<void> clear_bindings();

    /**
     * @brief Returns the number of columns in the current result set.
     * @return Result column count.
     */
    [[nodiscard]] int column_count() const noexcept;

    /**
     * @brief Tests whether a column in the current row contains SQL NULL.
     * @param index Zero-based column index.
     * @return `true` when the column is SQL NULL.
     */
    [[nodiscard]] bool column_is_null(int index) const noexcept;

    /**
     * @brief Reads a column in the current row as a 64-bit integer.
     * @param index Zero-based column index.
     * @return Value converted according to SQLite's conversion rules.
     */
    [[nodiscard]] std::int64_t column_int64(int index) const noexcept;

    /**
     * @brief Reads a column in the current row as a floating-point value.
     * @param index Zero-based column index.
     * @return Value converted according to SQLite's conversion rules.
     */
    [[nodiscard]] double column_double(int index) const noexcept;

    /**
     * @brief Reads a column in the current row as text.
     *
     * The returned view refers to SQLite-managed storage and remains valid only
     * until the statement is stepped, reset, finalized, or the value is read
     * through an API that performs a conversion.
     *
     * @param index Zero-based column index.
     * @return Borrowed text view, or an empty view for SQL NULL.
     */
    [[nodiscard]] std::string_view column_text(int index) const noexcept;

    /**
     * @brief Returns a result column's name.
     * @param index Zero-based column index.
     * @return A borrowed name valid until the statement is finalized, or an
     * empty view when SQLite provides no name.
     */
    [[nodiscard]] std::string_view column_name(int index) const noexcept;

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
    [[nodiscard]] Error make_error(int code, std::string_view operation) const;

    /**
     * @brief Resolves a named SQL parameter to its one-based SQLite index.
     * @param name Parameter name, with or without `:`, `@`, or `$` prefix.
     * @return Parameter index, or an SQLITE_RANGE error when it is unknown.
     */
    [[nodiscard]] Result<int> parameter_index(std::string_view name) const;

    /**
     * @brief Binds indexed arguments in order and stops after the first error.
     * @tparam Args Named argument types.
     * @param args Arguments to bind.
     * @return Success, or details of the first bind error.
     */
    template <typename... Args>
    [[nodiscard]]
    Result<void> bind_positional_all(Args&&... args)
    {
        auto count_result = validate_parameter_count(sizeof...(Args));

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
                result = bind(index, std::forward<decltype(value)>(value));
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
    Result<void> bind_named_all(Args&&... args)
    {
        auto count_result = validate_parameter_count(sizeof...(Args));

        if (!count_result)
        {
            return count_result;
        }

        Result<void> result{};

        auto bind_one = [&](auto&& argument)
        {
            if (result)
            {
                result = bind(std::forward<decltype(argument)>(argument));
            }
        };

        (bind_one(std::forward<Args>(args)),...);

        return result;
    }

    template <typename... Args>
    [[nodiscard]]
    Result<void> bind_all(Args&&... args)
    {
        if constexpr (sizeof...(Args) == 0)
        {
            return validate_parameter_count(0);
        }
        else if constexpr ((named_argument<Args> && ...))
        {
            return bind_named_all(std::forward<Args>(args)...);
        }
        else if constexpr ((named_argument<Args> || ...))
        {
            static_assert((named_argument<Args> && ...),
                          "Cannot mix positional values and sqlpp::arg() naemd "
                          "arguments in one call");

            return {};
        }
        else
        {
            return bind_positional_all(std::forward<Args>(args)...);
        }
    }

    [[nodiscard]] Result<void> validate_parameter_count(std::size_t supplied) const;

    sqlite3_stmt* statement_{};
};

} // namespace sqlpp
