#include "test.hpp"

#include <sqlpp.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <source_location>
#include <string>
#include <string_view>

namespace
{

// Verifies SQLite's one-based parameter indexing and typed value round-trips.
TEST(BindingTest, BindsByIndex)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare("SELECT ?, ?"));

    EXPECT_EQ(statement.parameterCount(), 2);
    EXPECT_FALSE(statement.bind(0, 42));
    EXPECT_FALSE(statement.bind(3, 42));
    EXPECT_TRUE(statement.bind(1, 42));
    EXPECT_TRUE(statement.bind(2, "indexed"));

    ASSERT_SQLPP_OK(hasRow, statement.step());
    ASSERT_TRUE(hasRow);
    ASSERT_SQLPP_OK(row, statement.currentRow());
    ASSERT_SQLPP_OK(number, row.get<std::int64_t>(0));
    ASSERT_SQLPP_OK(text, row.get<std::string>(1));
    EXPECT_EQ(number, 42);
    EXPECT_EQ(text, "indexed");
}

// Verifies that named arguments resolve SQL parameters and preserve their types.
TEST(BindingTest, BindsByName)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    const std::int64_t NUMBER = 5'000'000'000;
    const std::string NAME = "Alice";

    ASSERT_SQLPP_OK(query, database.query(
        "SELECT :number, :name, :active",
        sqlpp::arg("number", NUMBER),
        sqlpp::arg("name", NAME),
        sqlpp::arg("active", true)));

    ASSERT_SQLPP_OK(hasRow, query.step());
    ASSERT_TRUE(hasRow);
    ASSERT_SQLPP_OK(row, query.currentRow());
    ASSERT_SQLPP_OK(readNumber, row.get<std::int64_t>(0));
    ASSERT_SQLPP_OK(readName, row.get<std::string>(1));
    ASSERT_SQLPP_OK(active, row.get<bool>(2));
    EXPECT_EQ(readNumber, NUMBER);
    EXPECT_EQ(readName, NAME);
    EXPECT_TRUE(active);
}

// Verifies that binding an absent SQL parameter returns a structured range error.
TEST(BindingTest, RejectsUnknownNamedParameter)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare("SELECT :known"));

    auto result = statement.bind("missing", 1);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().kind(), sqlpp::ErrorKind::unknownParameter);
    EXPECT_FALSE(result.error().sqliteCode());
    EXPECT_EQ(result.error().message(), "Unknown SQL parameter ':missing'");
}

// Verifies that supported text views are copied and empty text remains SQL TEXT.
TEST(BindingTest, BindsTextRepresentationsAndEmptyText)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare(
        "SELECT ?, ?, ?, typeof(?), length(?)"));

    const std::string OWNED = "owned";
    const std::string_view VIEWED = "viewed";
    const std::string_view EMPTY;

    ASSERT_TRUE(statement.bind(1, OWNED));
    ASSERT_TRUE(statement.bind(2, VIEWED));
    ASSERT_TRUE(statement.bind(3, "literal"));
    ASSERT_TRUE(statement.bind(4, EMPTY));
    ASSERT_TRUE(statement.bind(5, EMPTY));
    ASSERT_SQLPP_OK(hasRow, statement.step());
    ASSERT_TRUE(hasRow);

    ASSERT_SQLPP_OK(row, statement.currentRow());
    ASSERT_SQLPP_OK(readOwned, row.get<std::string>(0));
    ASSERT_SQLPP_OK(readViewed, row.get<std::string>(1));
    ASSERT_SQLPP_OK(readLiteral, row.get<std::string>(2));
    ASSERT_SQLPP_OK(emptyType, row.get<std::string>(3));
    ASSERT_SQLPP_OK(emptyLength, row.get<std::int64_t>(4));
    EXPECT_EQ(readOwned, "owned");
    EXPECT_EQ(readViewed, "viewed");
    EXPECT_EQ(readLiteral, "literal");
    EXPECT_EQ(emptyType, "text");
    EXPECT_EQ(emptyLength, 0);
}

// Verifies lossless unsigned binding and rejection beyond SQLite's integer range.
TEST(BindingTest, ChecksUnsignedIntegerBoundaries)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare("SELECT ?"));

    const auto MAXIMUM = static_cast<std::uint64_t>(
        std::numeric_limits<std::int64_t>::max());
    ASSERT_TRUE(statement.bind(1, MAXIMUM));
    ASSERT_SQLPP_OK(hasRow, statement.step());
    ASSERT_TRUE(hasRow);
    ASSERT_SQLPP_OK(row, statement.currentRow());
    ASSERT_SQLPP_OK(value, row.get<std::int64_t>(0));
    EXPECT_EQ(value, std::numeric_limits<std::int64_t>::max());

    ASSERT_TRUE(statement.reset());
    const auto LOCATION = std::source_location::current();
    auto overflow = statement.bind(1, MAXIMUM + 1, LOCATION);
    ASSERT_FALSE(overflow);
    EXPECT_EQ(overflow.error().kind(), sqlpp::ErrorKind::adapterConversion);
    EXPECT_FALSE(overflow.error().sqliteCode());
    EXPECT_EQ(overflow.error().context().location.line(), LOCATION.line());
    EXPECT_EQ(overflow.error().context().parameter, 1);
    EXPECT_TRUE(overflow.error().message().contains(std::to_string(MAXIMUM + 1)));
}

// Verifies the high-level positional execute/query APIs from binding through read.
TEST(BindingTest, SupportsPositionalExecuteAndQuery)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_TRUE(database.execute(
        "CREATE TABLE users (name TEXT, age INTEGER, active INTEGER)"));
    ASSERT_TRUE(database.execute(
        "INSERT INTO users VALUES (?, ?, ?)", "Alice", 28, true));

    ASSERT_SQLPP_OK(query, database.query(
        "SELECT name, age, active FROM users WHERE name = ?", "Alice"));
    ASSERT_SQLPP_OK(hasRow, query.step());
    ASSERT_TRUE(hasRow);
    ASSERT_SQLPP_OK(row, query.currentRow());
    ASSERT_SQLPP_OK(name, row.get<std::string>(0));
    ASSERT_SQLPP_OK(age, row.get<std::int64_t>(1));
    ASSERT_SQLPP_OK(active, row.get<bool>(2));
    EXPECT_EQ(name, "Alice");
    EXPECT_EQ(age, 28);
    EXPECT_TRUE(active);
}

// Verifies that high-level queries reject missing or excess positional arguments.
TEST(BindingTest, ValidatesArgumentCount)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));

    auto tooFew = database.query("SELECT ?, ?", 1);
    ASSERT_FALSE(tooFew);
    EXPECT_EQ(tooFew.error().kind(),
              sqlpp::ErrorKind::parameterCountMismatch);
    EXPECT_FALSE(tooFew.error().sqliteCode());
    EXPECT_EQ(tooFew.error().message(),
              "Expected 2 SQL parameters, but received 1");

    auto tooMany = database.query("SELECT ?", 1, 2);
    ASSERT_FALSE(tooMany);
    EXPECT_EQ(tooMany.error().kind(),
              sqlpp::ErrorKind::parameterCountMismatch);
}

} // namespace
