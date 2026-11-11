#include "test.hpp"

#include <sqlpp.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <source_location>
#include <type_traits>
#include <utility>

namespace
{

// Verifies that Database exclusively owns its SQLite handle across a move.
TEST(DatabaseTest, OpensAndMoves)
{
    ASSERT_SQLPP_OK(source, sqlpp::Database::open(":memory:"));
    ASSERT_NE(source.native_handle(), nullptr);

    sqlpp::Database destination = std::move(source);
    EXPECT_NE(destination.native_handle(), nullptr);
    EXPECT_EQ(source.native_handle(), nullptr);
}

// Verifies that prepare accepts exactly one statement plus harmless trailing text.
TEST(DatabaseTest, PreparesExactlyOneStatement)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));

    EXPECT_TRUE(database.prepare("SELECT 1"));
    EXPECT_TRUE(database.prepare("SELECT 1; -- trailing comment"));
    auto empty = database.prepare("");
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().kind, sqlpp::ErrorKind::no_statement);

    auto whitespace = database.prepare("  \n\t");
    ASSERT_FALSE(whitespace);
    EXPECT_EQ(whitespace.error().kind, sqlpp::ErrorKind::no_statement);

    auto multiple = database.prepare("SELECT 1; SELECT 2");
    ASSERT_FALSE(multiple);
    EXPECT_EQ(multiple.error().kind, sqlpp::ErrorKind::multiple_statements);
    EXPECT_FALSE(multiple.error().sqlite_code);
    EXPECT_EQ(multiple.error().message, "Expected exactly one SQL statement");
}

// Verifies direct DML counts, including skipped inserts and unchanged updates.
TEST(DatabaseTest, ExecuteReturnsAffectedRowCount)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_TRUE(database.execute("CREATE TABLE items (id INTEGER PRIMARY KEY)"));

    auto inserted = database.execute("INSERT INTO items VALUES (?), (?)", 1, 2);
    static_assert(std::is_same_v<decltype(inserted), sqlpp::Result<std::int64_t>>);
    ASSERT_TRUE(inserted);
    EXPECT_EQ(*inserted, 2);

    ASSERT_SQLPP_OK(skipped, database.execute(
        "INSERT INTO items VALUES (?) ON CONFLICT DO NOTHING", 1));
    EXPECT_EQ(skipped, 0);

    ASSERT_SQLPP_OK(updated, database.execute("UPDATE items SET id = id"));
    EXPECT_EQ(updated, 2);

    ASSERT_SQLPP_OK(deleted, database.execute("DELETE FROM items WHERE id = ?", 1));
    EXPECT_EQ(deleted, 1);

    ASSERT_SQLPP_OK(unmatched, database.execute("DELETE FROM items WHERE id = ?", 1));
    EXPECT_EQ(unmatched, 0);
}

// Non-DML statements retain SQLite's previous DML count, not necessarily zero.
TEST(DatabaseTest, ExecutePreservesSqliteNonDmlCount)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_TRUE(database.execute("CREATE TABLE items (id INTEGER PRIMARY KEY)"));
    ASSERT_TRUE(database.execute("INSERT INTO items VALUES (1), (2)"));

    ASSERT_SQLPP_OK(count, database.execute("CREATE TABLE other (id INTEGER)"));
    EXPECT_EQ(count, 2);
}

// Verifies that invalid SQL is exposed through the library's structured errors.
TEST(DatabaseTest, ReportsSqlErrors)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_TRUE(database.execute(
        "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT NOT NULL)"));

    auto invalid = database.execute("not valid sql");
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().kind, sqlpp::ErrorKind::sqlite_failure);
    ASSERT_TRUE(invalid.error().sqlite_code);
    EXPECT_NE(*invalid.error().sqlite_code, SQLITE_OK);
    EXPECT_FALSE(invalid.error().message.empty());
    EXPECT_EQ(invalid.error().context.operation, sqlpp::Operation::prepare);
    EXPECT_EQ(invalid.error().context.caller, sqlpp::Operation::execute);

    const auto formatted = sqlpp::format_error(invalid.error());
    EXPECT_TRUE(formatted.contains("sqlpp: execute failed during prepare"));
    EXPECT_TRUE(formatted.contains("Kind: SQLite failure"));
    EXPECT_TRUE(formatted.contains("SQLite code:"));
}

// Verifies that execute never runs a statement with unbound parameters.
TEST(DatabaseTest, ExecuteRequiresAllParameters)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));

    auto result = database.execute("SELECT ?");

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().kind,
              sqlpp::ErrorKind::parameter_count_mismatch);
    EXPECT_FALSE(result.error().sqlite_code);
    EXPECT_EQ(result.error().context.operation, sqlpp::Operation::bind);
}

// Verifies that execute rejects row-producing SQL before applying its side effects.
TEST(DatabaseTest, ExecuteRejectsRowsBeforeStepping)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_TRUE(database.execute(
        "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT NOT NULL)"));

    auto returning = database.execute(
        "INSERT INTO users(name) VALUES ('Alice') RETURNING id");

    ASSERT_FALSE(returning);
    EXPECT_EQ(returning.error().kind,
              sqlpp::ErrorKind::result_rows_not_allowed);
    EXPECT_FALSE(returning.error().sqlite_code);
    EXPECT_EQ(returning.error().context.operation, sqlpp::Operation::execute);
    EXPECT_TRUE(returning.error().message.contains("use fetch<T>()"));

    ASSERT_SQLPP_OK(count_query,
                    database.query("SELECT COUNT(*) FROM users"));
    ASSERT_SQLPP_OK(has_row, count_query.step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, count_query.current_row());
    ASSERT_SQLPP_OK(count, row.get<std::int64_t>(0));
    EXPECT_EQ(count, 0);
}

// Verifies that variadic convenience APIs report the developer's call site.
TEST(DatabaseTest, VariadicQueryCapturesCallerLocation)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));

    const auto expected_line = std::source_location::current().line() + 1;
    auto result = database.query("SELECT ?");

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().context.location.file_name(),
              std::source_location::current().file_name());
    EXPECT_EQ(result.error().context.location.line(), expected_line);
}

static_assert(!std::is_default_constructible_v<sqlpp::Database>);
static_assert(!std::is_copy_constructible_v<sqlpp::Database>);
static_assert(std::is_move_constructible_v<sqlpp::Database>);

} // namespace
