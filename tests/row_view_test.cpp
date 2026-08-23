#include "test.hpp"

#include <sqlpp/database.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <source_location>
#include <string>

namespace
{

void test_typed_row_access_and_errors()
{
    auto database = sqlpp_test::open_memory_database();
    auto statement = SQLPP_REQUIRE(database.prepare(
        "SELECT 42, 2.5, 1, 'Alice', NULL"));

    auto before_step = statement.current_row();
    SQLPP_CHECK(!before_step);
    SQLPP_CHECK(before_step.error().code == SQLITE_MISUSE);

    SQLPP_CHECK(SQLPP_REQUIRE(statement.step()));
    auto row = SQLPP_REQUIRE(statement.current_row());
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::int64_t>(0)) == 42);
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<double>(1)) == 2.5);
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<bool>(2)));

    auto text = SQLPP_REQUIRE(row.get<std::string>(3));
    SQLPP_CHECK(text == "Alice");

    auto null_text = row.get<std::string>(4);
    SQLPP_CHECK(!null_text);
    SQLPP_CHECK(null_text.error().code == SQLITE_MISMATCH);

    auto invalid_column = row.get<std::int64_t>(5);
    SQLPP_CHECK(!invalid_column);
    SQLPP_CHECK(invalid_column.error().code == SQLITE_RANGE);

    SQLPP_CHECK(!SQLPP_REQUIRE(statement.step()));
    SQLPP_CHECK(text == "Alice");

    auto unavailable = row.get<std::string>(3);
    SQLPP_CHECK(!unavailable);
    SQLPP_CHECK(unavailable.error().code == SQLITE_MISUSE);
}

void test_optional_values()
{
    auto database = sqlpp_test::open_memory_database();
    const std::optional<std::int64_t> number = 42;
    const std::optional<std::string> text = "Alice";
    const std::optional<std::string> missing;

    auto query = SQLPP_REQUIRE(database.query(
        "SELECT ?, ?, ?",
        number,
        text,
        missing));
    SQLPP_CHECK(SQLPP_REQUIRE(query.step()));
    auto row = SQLPP_REQUIRE(query.current_row());

    auto read_number = SQLPP_REQUIRE(
        row.get<std::optional<std::int64_t>>(0));
    auto read_text = SQLPP_REQUIRE(
        row.get<std::optional<std::string>>(1));
    auto read_missing = SQLPP_REQUIRE(
        row.get<std::optional<std::string>>(2));

    SQLPP_CHECK(read_number == number);
    SQLPP_CHECK(read_text == text);
    SQLPP_CHECK(!read_missing.has_value());
}

void test_blob_and_empty_blob()
{
    auto database = sqlpp_test::open_memory_database();
    const sqlpp::Blob value{
        std::byte{0x00},
        std::byte{0x7F},
        std::byte{0xFF},
    };
    const sqlpp::Blob empty;

    auto query = SQLPP_REQUIRE(database.query(
        "SELECT ?, typeof(?), ?",
        value,
        empty,
        empty));
    SQLPP_CHECK(SQLPP_REQUIRE(query.step()));
    auto row = SQLPP_REQUIRE(query.current_row());

    SQLPP_CHECK(SQLPP_REQUIRE(row.get<sqlpp::Blob>(0)) == value);
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::string>(1)) == "blob");
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<sqlpp::Blob>(2)).empty());
}

void test_execute_and_read_optional_values()
{
    auto database = sqlpp_test::open_memory_database();
    SQLPP_CHECK(database.execute(
        "CREATE TABLE contacts (id INTEGER PRIMARY KEY, email TEXT NULL)"));

    const std::optional<std::string> email = "alice@example.com";
    SQLPP_CHECK(database.execute(
        "INSERT INTO contacts VALUES (?, ?), (?, ?)",
        1,
        email,
        2,
        std::nullopt));

    auto query = SQLPP_REQUIRE(database.query(
        "SELECT id, email FROM contacts ORDER BY id"));

    SQLPP_CHECK(SQLPP_REQUIRE(query.step()));
    auto first = SQLPP_REQUIRE(query.current_row());
    SQLPP_CHECK(SQLPP_REQUIRE(first.get<std::int64_t>(0)) == 1);
    SQLPP_CHECK(
        SQLPP_REQUIRE(first.get<std::optional<std::string>>(1)) == email);

    SQLPP_CHECK(SQLPP_REQUIRE(query.step()));
    auto second = SQLPP_REQUIRE(query.current_row());
    SQLPP_CHECK(SQLPP_REQUIRE(second.get<std::int64_t>(0)) == 2);
    SQLPP_CHECK(
        !SQLPP_REQUIRE(second.get<std::optional<std::string>>(1)).has_value());
}

void test_signed_integer_range_checks()
{
    auto database = sqlpp_test::open_memory_database();
    auto statement = SQLPP_REQUIRE(database.prepare(
        "SELECT 32767, 32768, -32769"));

    SQLPP_CHECK(SQLPP_REQUIRE(statement.step()));
    auto row = SQLPP_REQUIRE(statement.current_row());

    SQLPP_CHECK(
        SQLPP_REQUIRE(row.get<std::int16_t>(0)) == 32767);

    const auto location = std::source_location::current();
    auto positive_overflow = row.get<std::int16_t>(
        1, {.location = location});
    SQLPP_CHECK(!positive_overflow);
    SQLPP_CHECK(
        positive_overflow.error().code == SQLITE_MISMATCH);
    SQLPP_CHECK(
        positive_overflow.error().context.location.line() == location.line());
    SQLPP_CHECK(positive_overflow.error().context.column == 1);
    SQLPP_CHECK(
        positive_overflow.error().message
        == "SQLite integer value 32768 is outside the range of short");

    const auto formatted = sqlpp::format_error(positive_overflow.error());
    SQLPP_CHECK(formatted.contains("SQLPP read error"));
    SQLPP_CHECK(formatted.contains("SQL: SELECT 32767, 32768, -32769"));
    SQLPP_CHECK(formatted.contains("Column: 1"));

    auto negative_overflow = row.get<std::int16_t>(2);
    SQLPP_CHECK(!negative_overflow);
    SQLPP_CHECK(
        negative_overflow.error().code == SQLITE_MISMATCH);
}

void test_floating_point_range_checks()
{
    auto database = sqlpp_test::open_memory_database();
    auto statement = SQLPP_REQUIRE(database.prepare(
        "SELECT 3.5, 1e100"));

    SQLPP_CHECK(SQLPP_REQUIRE(statement.step()));
    auto row = SQLPP_REQUIRE(statement.current_row());

    SQLPP_CHECK(
        SQLPP_REQUIRE(row.get<float>(0)) == 3.5F);

    auto overflow = row.get<float>(1);
    SQLPP_CHECK(!overflow);
    SQLPP_CHECK(overflow.error().code == SQLITE_MISMATCH);
}

} // namespace

int main()
{
    test_typed_row_access_and_errors();
    test_optional_values();
    test_blob_and_empty_blob();
    test_execute_and_read_optional_values();
    test_signed_integer_range_checks();
    test_floating_point_range_checks();
}
