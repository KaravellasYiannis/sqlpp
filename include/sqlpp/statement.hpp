#pragma once

#include <sqlpp/error.hpp>
#include <sqlpp/row_view.hpp>
#include <sqlpp/sqlite_adapter.hpp>

#include <sqlite3.h>

#include <cstddef>
#include <string_view>
#include <utility>

namespace sqlpp
{

/** @brief Non-owning association between a parameter name and bound value. */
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

/** @brief Unique owner of a prepared SQLite statement. */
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
        auto result = sqlite_adapter<value_type>::bind(
            statement_,
            index,
            std::forward<T>(value));

        if (!result)
        {
            return std::unexpected(
                make_adapter_error(
                    std::move(result.error()), "bind", index,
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
        static_assert(
            bindable<T>,
            "\n\n"
            "\n------- SQLPP Compilation Error: -------\n"
            "Unsupported SQL binding type. "
            "Built-in bindable categories are null, bool, integral, "
            "floating-point, text, Blob, and std::optional<T>.\n"
            "Custom types require a sqlpp::sqlite_adapter<T> specialization.");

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
        static_assert(
            bindable<T>,
            "\n\n"
            "\n------- SQLPP Compilation Error: -------\n"
            "Unsupported SQL binding type. "
            "Built-in bindable categories are null, bool, integral, "
            "floating-point, text, Blob, and std::optional<T>.\n"
            "Custom types require a sqlpp::sqlite_adapter<T> specialization.");

        return {};
    }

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
        std::string_view operation,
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

        auto bind_one = [&](auto&& argument)
        {
            if (result)
            {
                result = bind(
                    std::forward<decltype(argument)>(argument), context);
            }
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
        std::string_view operation,
        int parameter,
        ErrorContext context) const;

    sqlite3_stmt* statement_{};
};

} // namespace sqlpp
