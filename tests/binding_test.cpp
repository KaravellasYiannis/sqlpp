#include "test.hpp"

#include <sqlpp/database.hpp>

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

    EXPECT_EQ(statement.parameter_count(), 2);
    EXPECT_FALSE(statement.bind(0, 42));
    EXPECT_FALSE(statement.bind(3, 42));
    EXPECT_TRUE(statement.bind(1, 42));
    EXPECT_TRUE(statement.bind(2, "indexed"));

    ASSERT_SQLPP_OK(has_row, statement.step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, statement.current_row());
    ASSERT_SQLPP_OK(number, row.get<std::int64_t>(0));
    ASSERT_SQLPP_OK(text, row.get<std::string>(1));
    EXPECT_EQ(number, 42);
    EXPECT_EQ(text, "indexed");
}

// Verifies that named arguments resolve SQL parameters and preserve their types.
TEST(BindingTest, BindsByName)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    const std::int64_t number = 5'000'000'000;
    const std::string name = "Alice";

    ASSERT_SQLPP_OK(query, database.query(
        "SELECT :number, :name, :active",
        sqlpp::arg("number", number),
        sqlpp::arg("name", name),
        sqlpp::arg("active", true)));

    ASSERT_SQLPP_OK(has_row, query.step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, query.current_row());
    ASSERT_SQLPP_OK(read_number, row.get<std::int64_t>(0));
    ASSERT_SQLPP_OK(read_name, row.get<std::string>(1));
    ASSERT_SQLPP_OK(active, row.get<bool>(2));
    EXPECT_EQ(read_number, number);
    EXPECT_EQ(read_name, name);
    EXPECT_TRUE(active);
}

// Verifies that binding an absent SQL parameter returns a structured range error.
TEST(BindingTest, RejectsUnknownNamedParameter)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare("SELECT :known"));

    auto result = statement.bind("missing", 1);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().kind, sqlpp::ErrorKind::unknown_parameter);
    EXPECT_FALSE(result.error().sqlite_code);
    EXPECT_EQ(result.error().message, "Unknown SQL parameter ':missing'");
}

// Verifies that supported text views are copied and empty text remains SQL TEXT.
TEST(BindingTest, BindsTextRepresentationsAndEmptyText)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare(
        "SELECT ?, ?, ?, typeof(?), length(?)"));

    const std::string owned = "owned";
    const std::string_view viewed = "viewed";
    const std::string_view empty;

    ASSERT_TRUE(statement.bind(1, owned));
    ASSERT_TRUE(statement.bind(2, viewed));
    ASSERT_TRUE(statement.bind(3, "literal"));
    ASSERT_TRUE(statement.bind(4, empty));
    ASSERT_TRUE(statement.bind(5, empty));
    ASSERT_SQLPP_OK(has_row, statement.step());
    ASSERT_TRUE(has_row);

    ASSERT_SQLPP_OK(row, statement.current_row());
    ASSERT_SQLPP_OK(read_owned, row.get<std::string>(0));
    ASSERT_SQLPP_OK(read_viewed, row.get<std::string>(1));
    ASSERT_SQLPP_OK(read_literal, row.get<std::string>(2));
    ASSERT_SQLPP_OK(empty_type, row.get<std::string>(3));
    ASSERT_SQLPP_OK(empty_length, row.get<std::int64_t>(4));
    EXPECT_EQ(read_owned, "owned");
    EXPECT_EQ(read_viewed, "viewed");
    EXPECT_EQ(read_literal, "literal");
    EXPECT_EQ(empty_type, "text");
    EXPECT_EQ(empty_length, 0);
}

// Verifies lossless unsigned binding and rejection beyond SQLite's integer range.
TEST(BindingTest, ChecksUnsignedIntegerBoundaries)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare("SELECT ?"));

    const auto maximum = static_cast<std::uint64_t>(
        std::numeric_limits<std::int64_t>::max());
    ASSERT_TRUE(statement.bind(1, maximum));
    ASSERT_SQLPP_OK(has_row, statement.step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, statement.current_row());
    ASSERT_SQLPP_OK(value, row.get<std::int64_t>(0));
    EXPECT_EQ(value, std::numeric_limits<std::int64_t>::max());

    ASSERT_TRUE(statement.reset());
    const auto location = std::source_location::current();
    auto overflow = statement.bind(1, maximum + 1, {.location = location});
    ASSERT_FALSE(overflow);
    EXPECT_EQ(overflow.error().kind, sqlpp::ErrorKind::adapter_conversion);
    EXPECT_FALSE(overflow.error().sqlite_code);
    EXPECT_EQ(overflow.error().context.location.line(), location.line());
    EXPECT_EQ(overflow.error().context.parameter, 1);
    EXPECT_TRUE(overflow.error().message.contains(std::to_string(maximum + 1)));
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
    ASSERT_SQLPP_OK(has_row, query.step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, query.current_row());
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

    auto too_few = database.query("SELECT ?, ?", 1);
    ASSERT_FALSE(too_few);
    EXPECT_EQ(too_few.error().kind,
              sqlpp::ErrorKind::parameter_count_mismatch);
    EXPECT_FALSE(too_few.error().sqlite_code);
    EXPECT_EQ(too_few.error().message,
              "Expected 2 SQL parameters, but received 1");

    auto too_many = database.query("SELECT ?", 1, 2);
    ASSERT_FALSE(too_many);
    EXPECT_EQ(too_many.error().kind,
              sqlpp::ErrorKind::parameter_count_mismatch);
}

} // namespace
