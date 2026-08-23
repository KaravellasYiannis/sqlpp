#include "test.hpp"

#include <sqlpp/database.hpp>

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

    ASSERT_SQLPP_OK(has_first_row, statement.step());
    ASSERT_TRUE(has_first_row);
    ASSERT_SQLPP_OK(first_row, statement.current_row());
    ASSERT_SQLPP_OK(first_value, first_row.get<std::int64_t>(0));
    EXPECT_EQ(first_value, 42);
    ASSERT_SQLPP_OK(completed, statement.step());
    EXPECT_FALSE(completed);

    ASSERT_TRUE(statement.reset());
    ASSERT_SQLPP_OK(has_repeated_row, statement.step());
    ASSERT_TRUE(has_repeated_row);
    ASSERT_SQLPP_OK(repeated_row, statement.current_row());
    ASSERT_SQLPP_OK(repeated_value, repeated_row.get<std::int64_t>(0));
    EXPECT_EQ(repeated_value, 42);

    ASSERT_TRUE(statement.reset());
    ASSERT_TRUE(statement.clear_bindings());
    ASSERT_SQLPP_OK(has_cleared_row, statement.step());
    ASSERT_TRUE(has_cleared_row);
    ASSERT_SQLPP_OK(cleared_row, statement.current_row());
    ASSERT_SQLPP_OK(cleared,
                    cleared_row.get<std::optional<std::int64_t>>(0));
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

    ASSERT_SQLPP_OK(has_row, statement->step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, statement->current_row());
    ASSERT_SQLPP_OK(value, row.get<std::int64_t>(0));
    EXPECT_EQ(value, 33);
}

// Verifies that Statement transfers exclusive ownership of its native handle.
TEST(StatementTest, Moves)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(source, database.prepare("SELECT 7"));

    sqlpp::Statement destination = std::move(source);
    EXPECT_NE(destination.native_handle(), nullptr);
    EXPECT_EQ(source.native_handle(), nullptr);
    ASSERT_SQLPP_OK(has_row, destination.step());
    EXPECT_TRUE(has_row);
}

static_assert(!std::is_default_constructible_v<sqlpp::Statement>);
static_assert(!std::is_copy_constructible_v<sqlpp::Statement>);
static_assert(std::is_move_constructible_v<sqlpp::Statement>);

} // namespace
