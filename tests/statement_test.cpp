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

TEST(StatementTest, ExecutesRepeatedlyWithReset)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_TRUE(database.execute("CREATE TABLE items (id INTEGER PRIMARY KEY)"));
    ASSERT_SQLPP_OK(insert, database.prepare("INSERT INTO items VALUES (?)"));

    ASSERT_SQLPP_OK(first, insert.execute(1));
    EXPECT_EQ(first, 1);
    ASSERT_SQLPP_OK(second, insert.execute(2));
    EXPECT_EQ(second, 1);

    auto duplicate = insert.execute(1);
    ASSERT_FALSE(duplicate);
    EXPECT_EQ(duplicate.error().kind(), sqlpp::ErrorKind::sqliteFailure);

    // Statement stays usable after a failed execution.
    ASSERT_SQLPP_OK(third, insert.execute(3));
    EXPECT_EQ(third, 1);

    ASSERT_SQLPP_OK(select, database.prepare("SELECT id FROM items"));
    auto rejected = select.execute();
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().kind(), sqlpp::ErrorKind::resultRowsNotAllowed);
}

static_assert(!std::is_default_constructible_v<sqlpp::Statement>);
static_assert(!std::is_copy_constructible_v<sqlpp::Statement>);
static_assert(std::is_move_constructible_v<sqlpp::Statement>);

} // namespace
