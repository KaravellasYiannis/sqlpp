#pragma once

#include <sqlpp/error.hpp>
#include <sqlpp/statement.hpp>

#include <sqlite3.h>

#include <string>
#include <string_view>
#include <utility>

namespace sqlpp
{

/** @brief SQL text paired with the source location of the calling expression. */
struct Sql
{
    std::string_view text;
    std::source_location location;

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
     * @return The owning database object, or details of the SQLite open error.
     */
    [[nodiscard]]
    static Result<Database> open(
        std::string_view path,
        ErrorContext context = {
            .location = std::source_location::current()});

    /**
     * @brief Executes one SQL statement that has no parameters or result rows.
     *
     * Statements with parameters or result columns are rejected before they
     * are stepped.
     *
     * @param sql SQL text to execute.
     * @return Success, or details of the SQLite execution error.
     */
    [[nodiscard]] Result<void> execute(
        std::string_view sql,
        ErrorContext context = {
            .location = std::source_location::current()});

    /**
     * @brief Compiles exactly one executable SQLite statement.
     *
     * Empty SQL and additional executable statements are rejected. Trailing
     * whitespace and comments are allowed.
     *
     * @param sql SQL text to prepare.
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
     * Named binding currently validates argument count but does not detect a
     * duplicated supplied name that leaves another parameter unbound.
     *
     * @tparam Args Parameter value types.
     * @param sql SQL text containing parameters.
     * @param args Values to bind to those parameters.
     * @return Success, or details of a prepare, bind, or step error.
     */
    template <typename... Args>
    requires(sizeof...(Args) > 0)
    [[nodiscard]] Result<void> execute(Sql sql, Args&&... args)
    {
        ErrorContext context{ .location = sql.location };
        auto statement = prepare(sql.text, context);
        if (!statement)
        {
            return std::unexpected(statement.error());
        }

        auto bound = statement->bind_all(context, std::forward<Args>(args)...);
        if (!bound)
        {
            return std::unexpected(bound.error());
        }

        return execute_prepared(*statement, sql.text, std::move(context));
    }

    /**
     * @brief Prepares a query and binds positional or named arguments.
     *
     * The returned statement has not been stepped. Call Statement::step() to
     * iterate over its rows.
     *
     * Named binding has the same duplicate-name limitation as execute().
     *
     * @tparam Args Parameter value types.
     * @param sql SQL text containing parameters.
     * @param args Values to bind to those parameters.
     * @return The prepared statement, or details of a prepare or bind error.
     */
    template <typename... Args>
    [[nodiscard]] Result<Statement> query(Sql sql, Args&&... args)
    {
        ErrorContext context{.location = sql.location};
        auto statement = prepare(sql.text, context);
        if (!statement)
        {
            return std::unexpected(statement.error());
        }

        auto bound = statement->bind_all(context, std::forward<Args>(args)...);
        if (!bound)
        {
            return std::unexpected(bound.error());
        }

        return std::move(*statement);
    }

    /**
     * @brief Returns the underlying SQLite connection handle.
     * @return A borrowed handle valid until this object is destroyed, moved
     * from, or move-assigned.
     */
    [[nodiscard]] sqlite3* native_handle() noexcept { return handle_; }

private:
    [[nodiscard]]
    Result<void> execute_prepared(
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
