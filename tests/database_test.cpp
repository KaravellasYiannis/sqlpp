#include "test.hpp"

#include <sqlpp/database.hpp>

#include <gtest/gtest.h>

#include <cstdint>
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
    EXPECT_FALSE(database.prepare(""));
    EXPECT_FALSE(database.prepare("  \n\t"));

    auto multiple = database.prepare("SELECT 1; SELECT 2");
    ASSERT_FALSE(multiple);
    EXPECT_EQ(multiple.error().message, "Expected exactly one SQL statement");
}

// Verifies that invalid SQL is exposed through the library's structured errors.
TEST(DatabaseTest, ReportsSqlErrors)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_TRUE(database.execute(
        "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT NOT NULL)"));

    auto invalid = database.execute("not valid sql");
    ASSERT_FALSE(invalid);
    EXPECT_NE(invalid.error().code, SQLITE_OK);
    EXPECT_FALSE(invalid.error().message.empty());
    EXPECT_EQ(invalid.error().context.operation, "prepare");
}

// Verifies that execute never runs a statement with unbound parameters.
TEST(DatabaseTest, ExecuteRequiresAllParameters)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));

    auto result = database.execute("SELECT ?");

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, SQLITE_RANGE);
    EXPECT_EQ(result.error().context.operation, "bind");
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
    EXPECT_EQ(returning.error().code, SQLITE_MISUSE);
    EXPECT_EQ(returning.error().context.operation, "execute");

    ASSERT_SQLPP_OK(count_query,
                    database.query("SELECT COUNT(*) FROM users"));
    ASSERT_SQLPP_OK(has_row, count_query.step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, count_query.current_row());
    ASSERT_SQLPP_OK(count, row.get<std::int64_t>(0));
    EXPECT_EQ(count, 0);
}

static_assert(!std::is_default_constructible_v<sqlpp::Database>);
static_assert(!std::is_copy_constructible_v<sqlpp::Database>);
static_assert(std::is_move_constructible_v<sqlpp::Database>);

} // namespace
