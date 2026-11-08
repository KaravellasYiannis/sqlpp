#include "test.hpp"

#include <sqlpp.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <source_location>
#include <string>

namespace
{

// Verifies typed reads, column bounds, null handling, and RowView lifetime rules.
TEST(RowViewTest, ProvidesTypedAccessAndErrors)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare(
        "SELECT 42, 2.5, 1, 'Alice', NULL"));

    auto before_step = statement.current_row();
    ASSERT_FALSE(before_step);
    EXPECT_EQ(before_step.error().kind, sqlpp::ErrorKind::no_current_row);

    ASSERT_SQLPP_OK(has_row, statement.step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, statement.current_row());
    ASSERT_SQLPP_OK(integer, row.get<std::int64_t>(0));
    ASSERT_SQLPP_OK(real, row.get<double>(1));
    ASSERT_SQLPP_OK(boolean, row.get<bool>(2));
    EXPECT_EQ(integer, 42);
    EXPECT_DOUBLE_EQ(real, 2.5);
    EXPECT_TRUE(boolean);

    ASSERT_SQLPP_OK(text, row.get<std::string>(3));
    EXPECT_EQ(text, "Alice");

    auto null_text = row.get<std::string>(4);
    ASSERT_FALSE(null_text);
    EXPECT_EQ(null_text.error().kind, sqlpp::ErrorKind::unexpected_null);

    auto invalid_column = row.get<std::int64_t>(5);
    ASSERT_FALSE(invalid_column);
    EXPECT_EQ(invalid_column.error().kind,
              sqlpp::ErrorKind::column_out_of_range);

    ASSERT_SQLPP_OK(completed, statement.step());
    EXPECT_FALSE(completed);
    EXPECT_EQ(text, "Alice");

    auto unavailable = row.get<std::string>(3);
    ASSERT_FALSE(unavailable);
    EXPECT_EQ(unavailable.error().kind, sqlpp::ErrorKind::no_current_row);
}

// Verifies that optional values map bidirectionally between C++ and SQL NULL.
TEST(RowViewTest, ReadsOptionalValues)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    const std::optional<std::int64_t> number = 42;
    const std::optional<std::string> text = "Alice";
    const std::optional<std::string> missing;

    ASSERT_SQLPP_OK(query,
                    database.query("SELECT ?, ?, ?", number, text, missing));
    ASSERT_SQLPP_OK(has_row, query.step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, query.current_row());

    ASSERT_SQLPP_OK(read_number,
                    row.get<std::optional<std::int64_t>>(0));
    ASSERT_SQLPP_OK(read_text,
                    row.get<std::optional<std::string>>(1));
    ASSERT_SQLPP_OK(read_missing,
                    row.get<std::optional<std::string>>(2));

    EXPECT_EQ(read_number, number);
    EXPECT_EQ(read_text, text);
    EXPECT_FALSE(read_missing.has_value());
}

// Verifies binary round-trips and that an empty blob remains a SQL BLOB.
TEST(RowViewTest, ReadsBlobsAndEmptyBlobs)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    const sqlpp::Blob value{
        std::byte{0x00},
        std::byte{0x7F},
        std::byte{0xFF},
    };
    const sqlpp::Blob empty;

    ASSERT_SQLPP_OK(query,
                    database.query("SELECT ?, typeof(?), ?",
                                   value, empty, empty));
    ASSERT_SQLPP_OK(has_row, query.step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, query.current_row());

    ASSERT_SQLPP_OK(read_value, row.get<sqlpp::Blob>(0));
    ASSERT_SQLPP_OK(empty_type, row.get<std::string>(1));
    ASSERT_SQLPP_OK(read_empty, row.get<sqlpp::Blob>(2));
    EXPECT_EQ(read_value, value);
    EXPECT_EQ(empty_type, "blob");
    EXPECT_TRUE(read_empty.empty());
}

// Verifies nullable values through the complete execute and multi-row query flow.
TEST(RowViewTest, ExecutesAndReadsOptionalValues)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_TRUE(database.execute(
        "CREATE TABLE contacts (id INTEGER PRIMARY KEY, email TEXT NULL)"));

    const std::optional<std::string> email = "alice@example.com";
    ASSERT_TRUE(database.execute(
        "INSERT INTO contacts VALUES (?, ?), (?, ?)",
        1, email, 2, std::nullopt));

    ASSERT_SQLPP_OK(query, database.query(
        "SELECT id, email FROM contacts ORDER BY id"));

    ASSERT_SQLPP_OK(has_first_row, query.step());
    ASSERT_TRUE(has_first_row);
    ASSERT_SQLPP_OK(first, query.current_row());
    ASSERT_SQLPP_OK(first_id, first.get<std::int64_t>(0));
    ASSERT_SQLPP_OK(first_email,
                    first.get<std::optional<std::string>>(1));
    EXPECT_EQ(first_id, 1);
    EXPECT_EQ(first_email, email);

    ASSERT_SQLPP_OK(has_second_row, query.step());
    ASSERT_TRUE(has_second_row);
    ASSERT_SQLPP_OK(second, query.current_row());
    ASSERT_SQLPP_OK(second_id, second.get<std::int64_t>(0));
    ASSERT_SQLPP_OK(second_email,
                    second.get<std::optional<std::string>>(1));
    EXPECT_EQ(second_id, 2);
    EXPECT_FALSE(second_email.has_value());
}

// Verifies checked narrowing of SQLite integers and the resulting error context.
TEST(RowViewTest, ChecksSignedIntegerRanges)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare(
        "SELECT 32767, 32768, -32769"));

    ASSERT_SQLPP_OK(has_row, statement.step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, statement.current_row());

    ASSERT_SQLPP_OK(maximum, row.get<std::int16_t>(0));
    EXPECT_EQ(maximum, 32767);

    const auto location = std::source_location::current();
    auto positive_overflow = row.get<std::int16_t>( 1, location);
    ASSERT_FALSE(positive_overflow);
    EXPECT_EQ(positive_overflow.error().kind,
              sqlpp::ErrorKind::adapter_conversion);
    EXPECT_FALSE(positive_overflow.error().sqlite_code);
    EXPECT_EQ(positive_overflow.error().context.location.line(),
              location.line());
    EXPECT_EQ(positive_overflow.error().context.column, 1);
    EXPECT_EQ(positive_overflow.error().message,
              "Integer value 32768 cannot be represented as short int");

    const auto formatted = sqlpp::format_error(positive_overflow.error());
    EXPECT_TRUE(formatted.contains("sqlpp: read failed"));
    EXPECT_TRUE(formatted.contains("Kind: adapter conversion"));
    EXPECT_FALSE(formatted.contains("SQLite code:"));
    EXPECT_TRUE(formatted.contains("SQL: SELECT 32767, 32768, -32769"));
    EXPECT_TRUE(formatted.contains("index 1 (zero-based)"));

    auto negative_overflow = row.get<std::int16_t>(2);
    ASSERT_FALSE(negative_overflow);
    EXPECT_EQ(negative_overflow.error().kind,
              sqlpp::ErrorKind::adapter_conversion);
}

// Verifies checked floating-point narrowing instead of silent overflow.
TEST(RowViewTest, ChecksFloatingPointRanges)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare("SELECT 3.5, 1e100"));

    ASSERT_SQLPP_OK(has_row, statement.step());
    ASSERT_TRUE(has_row);
    ASSERT_SQLPP_OK(row, statement.current_row());

    ASSERT_SQLPP_OK(value, row.get<float>(0));
    EXPECT_FLOAT_EQ(value, 3.5F);

    auto overflow = row.get<float>(1);
    ASSERT_FALSE(overflow);
    EXPECT_EQ(overflow.error().kind, sqlpp::ErrorKind::adapter_conversion);
    EXPECT_TRUE(overflow.error().message.contains("float"));
    EXPECT_FALSE(overflow.error().message.contains("unknown"));
}

} // namespace
