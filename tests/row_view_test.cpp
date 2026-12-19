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

    auto beforeStep = statement.currentRow();
    ASSERT_FALSE(beforeStep);
    EXPECT_EQ(beforeStep.error().kind(), sqlpp::ErrorKind::noCurrentRow);

    ASSERT_SQLPP_OK(hasRow, statement.step());
    ASSERT_TRUE(hasRow);
    ASSERT_SQLPP_OK(row, statement.currentRow());
    ASSERT_SQLPP_OK(integer, row.get<std::int64_t>(0));
    ASSERT_SQLPP_OK(real, row.get<double>(1));
    ASSERT_SQLPP_OK(boolean, row.get<bool>(2));
    EXPECT_EQ(integer, 42);
    EXPECT_DOUBLE_EQ(real, 2.5);
    EXPECT_TRUE(boolean);

    ASSERT_SQLPP_OK(text, row.get<std::string>(3));
    EXPECT_EQ(text, "Alice");

    auto nullText = row.get<std::string>(4);
    ASSERT_FALSE(nullText);
    EXPECT_EQ(nullText.error().kind(), sqlpp::ErrorKind::unexpectedNull);

    auto invalidColumn = row.get<std::int64_t>(5);
    ASSERT_FALSE(invalidColumn);
    EXPECT_EQ(invalidColumn.error().kind(),
              sqlpp::ErrorKind::columnOutOfRange);

    ASSERT_SQLPP_OK(completed, statement.step());
    EXPECT_FALSE(completed);
    EXPECT_EQ(text, "Alice");

    auto unavailable = row.get<std::string>(3);
    ASSERT_FALSE(unavailable);
    EXPECT_EQ(unavailable.error().kind(), sqlpp::ErrorKind::noCurrentRow);
}

// Verifies that optional values map bidirectionally between C++ and SQL NULL.
TEST(RowViewTest, ReadsOptionalValues)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    const std::optional<std::int64_t> NUMBER = 42;
    const std::optional<std::string> TEXT = "Alice";
    const std::optional<std::string> MISSING;

    ASSERT_SQLPP_OK(query,
                    database.query("SELECT ?, ?, ?", NUMBER, TEXT, MISSING));
    ASSERT_SQLPP_OK(hasRow, query.step());
    ASSERT_TRUE(hasRow);
    ASSERT_SQLPP_OK(row, query.currentRow());

    ASSERT_SQLPP_OK(readNumber,
                    row.get<std::optional<std::int64_t>>(0));
    ASSERT_SQLPP_OK(readText,
                    row.get<std::optional<std::string>>(1));
    ASSERT_SQLPP_OK(readMissing,
                    row.get<std::optional<std::string>>(2));

    EXPECT_EQ(readNumber, NUMBER);
    EXPECT_EQ(readText, TEXT);
    EXPECT_FALSE(readMissing.has_value());
}

// Verifies binary round-trips and that an empty blob remains a SQL BLOB.
TEST(RowViewTest, ReadsBlobsAndEmptyBlobs)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    const sqlpp::Blob VALUE{
        std::byte{0x00},
        std::byte{0x7F},
        std::byte{0xFF},
    };
    const sqlpp::Blob EMPTY;

    ASSERT_SQLPP_OK(query,
                    database.query("SELECT ?, typeof(?), ?",
                                   VALUE, EMPTY, EMPTY));
    ASSERT_SQLPP_OK(hasRow, query.step());
    ASSERT_TRUE(hasRow);
    ASSERT_SQLPP_OK(row, query.currentRow());

    ASSERT_SQLPP_OK(readValue, row.get<sqlpp::Blob>(0));
    ASSERT_SQLPP_OK(emptyType, row.get<std::string>(1));
    ASSERT_SQLPP_OK(readEmpty, row.get<sqlpp::Blob>(2));
    EXPECT_EQ(readValue, VALUE);
    EXPECT_EQ(emptyType, "blob");
    EXPECT_TRUE(readEmpty.empty());
}

// Verifies nullable values through the complete execute and multi-row query flow.
TEST(RowViewTest, ExecutesAndReadsOptionalValues)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_TRUE(database.execute(
        "CREATE TABLE contacts (id INTEGER PRIMARY KEY, email TEXT NULL)"));

    const std::optional<std::string> EMAIL = "alice@example.com";
    ASSERT_TRUE(database.execute(
        "INSERT INTO contacts VALUES (?, ?), (?, ?)",
        1, EMAIL, 2, std::nullopt));

    ASSERT_SQLPP_OK(query, database.query(
        "SELECT id, email FROM contacts ORDER BY id"));

    ASSERT_SQLPP_OK(hasFirstRow, query.step());
    ASSERT_TRUE(hasFirstRow);
    ASSERT_SQLPP_OK(first, query.currentRow());
    ASSERT_SQLPP_OK(firstId, first.get<std::int64_t>(0));
    ASSERT_SQLPP_OK(firstEmail,
                    first.get<std::optional<std::string>>(1));
    EXPECT_EQ(firstId, 1);
    EXPECT_EQ(firstEmail, EMAIL);

    ASSERT_SQLPP_OK(hasSecondRow, query.step());
    ASSERT_TRUE(hasSecondRow);
    ASSERT_SQLPP_OK(second, query.currentRow());
    ASSERT_SQLPP_OK(secondId, second.get<std::int64_t>(0));
    ASSERT_SQLPP_OK(secondEmail,
                    second.get<std::optional<std::string>>(1));
    EXPECT_EQ(secondId, 2);
    EXPECT_FALSE(secondEmail.has_value());
}

// Verifies checked narrowing of SQLite integers and the resulting error context.
TEST(RowViewTest, ChecksSignedIntegerRanges)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare(
        "SELECT 32767, 32768, -32769"));

    ASSERT_SQLPP_OK(hasRow, statement.step());
    ASSERT_TRUE(hasRow);
    ASSERT_SQLPP_OK(row, statement.currentRow());

    ASSERT_SQLPP_OK(maximum, row.get<std::int16_t>(0));
    EXPECT_EQ(maximum, 32767);

    const auto LOCATION = std::source_location::current();
    auto positiveOverflow = row.get<std::int16_t>( 1, LOCATION);
    ASSERT_FALSE(positiveOverflow);
    EXPECT_EQ(positiveOverflow.error().kind(),
              sqlpp::ErrorKind::adapterConversion);
    EXPECT_FALSE(positiveOverflow.error().sqliteCode());
    EXPECT_EQ(positiveOverflow.error().context().location.line(),
              LOCATION.line());
    EXPECT_EQ(positiveOverflow.error().context().column, 1);
    EXPECT_EQ(positiveOverflow.error().message(),
              "Integer value 32768 cannot be represented as short int");

    const auto FORMATTED = sqlpp::formatError(positiveOverflow.error());
    EXPECT_TRUE(FORMATTED.contains("sqlpp: read failed"));
    EXPECT_TRUE(FORMATTED.contains("Kind: adapter conversion"));
    EXPECT_FALSE(FORMATTED.contains("SQLite code:"));
    EXPECT_TRUE(FORMATTED.contains("SQL: SELECT 32767, 32768, -32769"));
    EXPECT_TRUE(FORMATTED.contains("index 1 (zero-based)"));

    auto negativeOverflow = row.get<std::int16_t>(2);
    ASSERT_FALSE(negativeOverflow);
    EXPECT_EQ(negativeOverflow.error().kind(),
              sqlpp::ErrorKind::adapterConversion);
}

// Verifies checked floating-point narrowing instead of silent overflow.
TEST(RowViewTest, ChecksFloatingPointRanges)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.prepare("SELECT 3.5, 1e100"));

    ASSERT_SQLPP_OK(hasRow, statement.step());
    ASSERT_TRUE(hasRow);
    ASSERT_SQLPP_OK(row, statement.currentRow());

    ASSERT_SQLPP_OK(value, row.get<float>(0));
    EXPECT_FLOAT_EQ(value, 3.5F);

    auto overflow = row.get<float>(1);
    ASSERT_FALSE(overflow);
    EXPECT_EQ(overflow.error().kind(), sqlpp::ErrorKind::adapterConversion);
    EXPECT_TRUE(overflow.error().message().contains("float"));
    EXPECT_FALSE(overflow.error().message().contains("unknown"));
}

} // namespace
