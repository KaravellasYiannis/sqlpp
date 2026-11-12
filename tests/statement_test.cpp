#include "test.hpp"

#include <sqlpp.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

namespace
{

// Verifies Statement's row/completion states and reuse after reset or clear.
TEST(StatementTest, StepsToCompletionAndResets)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare("SELECT ?"));
    ASSERT_TRUE(statement.bind(1, 42));

    ASSERT_SQLPP_OK(hasFirstRow, statement.step());
    ASSERT_TRUE(hasFirstRow);
    ASSERT_SQLPP_OK(firstRow, statement.currentRow());
    ASSERT_SQLPP_OK(firstValue, firstRow.get<std::int64_t>(0));
    EXPECT_EQ(firstValue, 42);
    ASSERT_SQLPP_OK(completed, statement.step());
    EXPECT_FALSE(completed);

    ASSERT_TRUE(statement.reset());
    ASSERT_SQLPP_OK(hasRepeatedRow, statement.step());
    ASSERT_TRUE(hasRepeatedRow);
    ASSERT_SQLPP_OK(repeatedRow, statement.currentRow());
    ASSERT_SQLPP_OK(repeatedValue, repeatedRow.get<std::int64_t>(0));
    EXPECT_EQ(repeatedValue, 42);

    ASSERT_TRUE(statement.reset());
    ASSERT_TRUE(statement.clearBindings());
    ASSERT_SQLPP_OK(hasClearedRow, statement.step());
    ASSERT_TRUE(hasClearedRow);
    ASSERT_SQLPP_OK(clearedRow, statement.currentRow());
    ASSERT_SQLPP_OK(cleared,
                    clearedRow.get<std::optional<std::int64_t>>(0));
    EXPECT_FALSE(cleared.has_value());
}

// Verifies that a prepared statement keeps its SQLite connection alive.
TEST(StatementTest, OutlivesDatabaseWrapper)
{
    std::optional<sqlpp::Statement> statement;
    {
        ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
        ASSERT_SQLPP_OK(prepared, database.prepare("SELECT 33"));
        statement.emplace(std::move(prepared));
    }

    ASSERT_SQLPP_OK(hasRow, statement->step());
    ASSERT_TRUE(hasRow);
    ASSERT_SQLPP_OK(row, statement->currentRow());
    ASSERT_SQLPP_OK(value, row.get<std::int64_t>(0));
    EXPECT_EQ(value, 33);
}

// Verifies that Statement transfers exclusive ownership of its native handle.
TEST(StatementTest, Moves)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(source, database.prepare("SELECT 7"));

    sqlpp::Statement destination = std::move(source);
    EXPECT_NE(destination.nativeHandle(), nullptr);
    EXPECT_EQ(source.nativeHandle(), nullptr);
    ASSERT_SQLPP_OK(hasRow, destination.step());
    EXPECT_TRUE(hasRow);
}

static_assert(!std::is_default_constructible_v<sqlpp::Statement>);
static_assert(!std::is_copy_constructible_v<sqlpp::Statement>);
static_assert(std::is_move_constructible_v<sqlpp::Statement>);

} // namespace
