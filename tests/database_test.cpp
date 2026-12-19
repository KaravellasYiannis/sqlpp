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
    ASSERT_NE(source.nativeHandle(), nullptr);

    sqlpp::Database destination = std::move(source);
    EXPECT_NE(destination.nativeHandle(), nullptr);
    EXPECT_EQ(source.nativeHandle(), nullptr);
}

// Verifies that prepare accepts exactly one statement plus harmless trailing text.
TEST(DatabaseTest, PreparesExactlyOneStatement)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));

    EXPECT_TRUE(database.prepare("SELECT 1"));
    EXPECT_TRUE(database.prepare("SELECT 1; -- trailing comment"));
    auto empty = database.prepare("");
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().kind(), sqlpp::ErrorKind::noStatement);

    auto whitespace = database.prepare("  \n\t");
    ASSERT_FALSE(whitespace);
    EXPECT_EQ(whitespace.error().kind(), sqlpp::ErrorKind::noStatement);

    auto multiple = database.prepare("SELECT 1; SELECT 2");
    ASSERT_FALSE(multiple);
    EXPECT_EQ(multiple.error().kind(), sqlpp::ErrorKind::multipleStatements);
    EXPECT_FALSE(multiple.error().sqliteCode());
    EXPECT_EQ(multiple.error().message(), "Expected exactly one SQL statement");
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
    EXPECT_EQ(invalid.error().kind(), sqlpp::ErrorKind::sqliteFailure);
    ASSERT_TRUE(invalid.error().sqliteCode());
    EXPECT_NE(*invalid.error().sqliteCode(), SQLITE_OK);
    EXPECT_FALSE(invalid.error().message().empty());
    EXPECT_EQ(invalid.error().context().operation, sqlpp::Operation::prepare);
    EXPECT_EQ(invalid.error().context().caller, sqlpp::Operation::execute);

    const auto FORMATTED = sqlpp::formatError(invalid.error());
    EXPECT_TRUE(FORMATTED.contains("sqlpp: execute failed during prepare"));
    EXPECT_TRUE(FORMATTED.contains("Kind: SQLite failure"));
    EXPECT_TRUE(FORMATTED.contains("SQLite code:"));
}

// Verifies that execute never runs a statement with unbound parameters.
TEST(DatabaseTest, ExecuteRequiresAllParameters)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));

    auto result = database.execute("SELECT ?");

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().kind(),
              sqlpp::ErrorKind::parameterCountMismatch);
    EXPECT_FALSE(result.error().sqliteCode());
    EXPECT_EQ(result.error().context().operation, sqlpp::Operation::bind);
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
    EXPECT_EQ(returning.error().kind(),
              sqlpp::ErrorKind::resultRowsNotAllowed);
    EXPECT_FALSE(returning.error().sqliteCode());
    EXPECT_EQ(returning.error().context().operation, sqlpp::Operation::execute);
    EXPECT_TRUE(returning.error().message().contains("use fetch<T>()"));

    ASSERT_SQLPP_OK(countQuery,
                    database.query("SELECT COUNT(*) FROM users"));
    ASSERT_SQLPP_OK(hasRow, countQuery.step());
    ASSERT_TRUE(hasRow);
    ASSERT_SQLPP_OK(row, countQuery.currentRow());
    ASSERT_SQLPP_OK(count, row.get<std::int64_t>(0));
    EXPECT_EQ(count, 0);
}

// Verifies that variadic convenience APIs report the developer's call site.
TEST(DatabaseTest, VariadicQueryCapturesCallerLocation)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));

    const auto EXPECTED_LINE = std::source_location::current().line() + 1;
    auto result = database.query("SELECT ?");

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().context().location.file_name(),
              std::source_location::current().file_name());
    EXPECT_EQ(result.error().context().location.line(), EXPECTED_LINE);
}

TEST(DatabaseTest, SupportsOpenOptions)
{
    ASSERT_SQLPP_OK(serialized, sqlpp::Database::open(":memory:", {.serialized = true}));
    EXPECT_TRUE(serialized.execute("CREATE TABLE items (id INTEGER)"));

    auto missing =
        sqlpp::Database::open("/nonexistent_sqlpp_dir/test.db", {.create = false});
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().kind(), sqlpp::ErrorKind::sqliteFailure);

    ASSERT_SQLPP_OK(readOnly, sqlpp::Database::open(":memory:", {.readOnly = true}));
    auto write = readOnly.execute("CREATE TABLE items (id INTEGER)");
    ASSERT_FALSE(write);
    EXPECT_EQ(write.error().kind(), sqlpp::ErrorKind::sqliteFailure);
}

static_assert(!std::is_default_constructible_v<sqlpp::Database>);
static_assert(!std::is_copy_constructible_v<sqlpp::Database>);
static_assert(std::is_move_constructible_v<sqlpp::Database>);

} // namespace
