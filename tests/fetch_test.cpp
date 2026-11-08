#include "test.hpp"

#include <cstdint>
#include <limits>
#include <optional>
#include <source_location>
#include <string>
#include <vector>

namespace
{
struct FetchUser
{
    std::int64_t id;
    std::string name;
    std::optional<std::string> email;
};

using FetchId = sqlpp_test::IdRow;

TEST(FetchTest, MapsFieldsByNameAndOwnsResults)
{
    std::vector<FetchUser> saved;
    {
        ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
        ASSERT_TRUE(database.execute(
            "CREATE TABLE users (id INTEGER, name TEXT, email TEXT, active INTEGER)"));
        const std::string username = "John's name";
        ASSERT_TRUE(database.execute("INSERT INTO users VALUES (?, ?, ?, ?)",
                                     1,
                                     username,
                                     std::optional<std::string>{"john@example.com"},
                                     true));
        ASSERT_TRUE(database.execute(
            "INSERT INTO users VALUES (?, ?, ?, ?)", 2, username, std::nullopt, true));

        // SQL aliases, column reordering, and extra columns all work.
        ASSERT_SQLPP_OK(
            users,
            database.fetch<FetchUser>("SELECT email, name AS name, active, id FROM users "
                                      "WHERE active = ? AND name = ? ORDER BY id",
                                      true,
                                      username));
        ASSERT_EQ(users.size(), 2);
        EXPECT_EQ(users[0].id, 1);
        EXPECT_EQ(users[0].email, "john@example.com");
        EXPECT_FALSE(users[1].email);
        saved = std::move(users);
    }
    EXPECT_EQ(saved[0].name, "John's name");
    EXPECT_EQ(saved[1].id, 2);
    EXPECT_EQ(saved[0].email, "john@example.com");
}

TEST(FetchTest, ReturnsAnEmptyCollection)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(rows, database.fetch<FetchId>("SELECT 1 AS id WHERE 0"));
    EXPECT_TRUE(rows.empty());
}

TEST(FetchTest, ValidatesMissingFieldsEvenWithoutRows)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    const auto line = std::source_location::current().line() + 1;
    auto rows = database.fetch<FetchId>("SELECT 1 AS wrong_name WHERE 0");
    ASSERT_FALSE(rows);
    EXPECT_EQ(rows.error().kind, sqlpp::ErrorKind::missing_column);
    EXPECT_TRUE(rows.error().message.contains("Returned columns: \"wrong_name\""));
    EXPECT_TRUE(rows.error().message.contains("case-sensitive"));
    EXPECT_TRUE(rows.error().message.contains("SQL alias"));
    EXPECT_FALSE(rows.error().context.row);
    EXPECT_TRUE(rows.error().message.contains("id"));
    EXPECT_EQ(rows.error().context.operation, sqlpp::Operation::map);
    EXPECT_EQ(rows.error().context.sql, "SELECT 1 AS wrong_name WHERE 0");
    EXPECT_EQ(rows.error().context.location.line(), line);
    EXPECT_EQ(rows.error().context.caller, sqlpp::Operation::fetch);
    EXPECT_TRUE(rows.error().context.row_type.contains("IdRow"));
}

TEST(FetchTest, RejectsDuplicateMatchingColumns)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    auto rows = database.fetch<FetchId>("SELECT 1 AS id, 2 AS id");
    ASSERT_FALSE(rows);
    EXPECT_EQ(rows.error().kind, sqlpp::ErrorKind::duplicate_column);
    EXPECT_TRUE(rows.error().message.contains("indexes 0 and 1 (zero-based)"));
    EXPECT_TRUE(rows.error().message.contains("distinct SQL aliases"));
    EXPECT_TRUE(rows.error().message.contains("id"));
}

TEST(FetchTest, ReportsFieldConversionErrorsAtTheCallSite)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    const auto line = std::source_location::current().line() + 1;
    auto rows = database.fetch<FetchId>("SELECT 'hello' AS id");
    ASSERT_FALSE(rows);
    EXPECT_EQ(rows.error().kind, sqlpp::ErrorKind::adapter_conversion);
    EXPECT_EQ(rows.error().context.column, 0);
    EXPECT_EQ(rows.error().context.column_name, "id");
    EXPECT_EQ(rows.error().context.cpp_type, "int");
    EXPECT_EQ(rows.error().context.row, 1);
    EXPECT_EQ(rows.error().context.location.line(), line);
    EXPECT_EQ(rows.error().context.caller, sqlpp::Operation::fetch);
    EXPECT_TRUE(rows.error().context.row_type.contains("IdRow"));
    EXPECT_EQ(rows.error().context.field, "id");
    EXPECT_TRUE(rows.error().message.contains("Expected SQLite INTEGER, got TEXT"));
}

TEST(FetchTest, RejectsUnexpectedNullAndOutOfRangeValues)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    auto null = database.fetch<FetchId>("SELECT NULL AS id");
    ASSERT_FALSE(null);
    EXPECT_EQ(null.error().kind, sqlpp::ErrorKind::unexpected_null);
    EXPECT_EQ(null.error().context.field, "id");

    struct Small
    {
        std::int16_t id;
    };
    auto overflow = database.fetch<Small>("SELECT 32768 AS id");
    ASSERT_FALSE(overflow);
    EXPECT_EQ(overflow.error().kind, sqlpp::ErrorKind::adapter_conversion);

    struct Unsigned
    {
        unsigned int id;
    };
    auto negative = database.fetch<Unsigned>("SELECT -1 AS id");
    ASSERT_FALSE(negative);
    EXPECT_EQ(negative.error().kind, sqlpp::ErrorKind::adapter_conversion);
}

TEST(FetchTest, DiscardsPartialResultsOnDecodeFailure)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    auto rows = database.fetch<FetchId>("SELECT 1 AS id UNION ALL SELECT 'bad'");
    ASSERT_FALSE(rows);
    EXPECT_EQ(rows.error().kind, sqlpp::ErrorKind::adapter_conversion);
    EXPECT_EQ(rows.error().context.row, 2);
    EXPECT_EQ(rows.error().context.field, "id");
    EXPECT_EQ(rows.error().context.column_name, "id");
    EXPECT_EQ(rows.error().context.cpp_type, "int");
    EXPECT_TRUE(sqlpp::format_error(rows.error()).contains("Result row: 2 (one-based)"));
}

TEST(FetchTest, ReportsErrorsWhileExecutingLaterRows)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    auto rows =
        database.fetch<FetchId>("WITH numbers(value) AS (VALUES (1), (-9223372036854775808)) "
                                "SELECT abs(value) AS id FROM numbers");
    ASSERT_FALSE(rows);
    EXPECT_EQ(rows.error().kind, sqlpp::ErrorKind::sqlite_failure);
    EXPECT_EQ(rows.error().context.operation, sqlpp::Operation::step);
    EXPECT_EQ(rows.error().context.caller, sqlpp::Operation::fetch);
    EXPECT_EQ(rows.error().context.row, 2);
    EXPECT_TRUE(rows.error().context.field.empty());
}

TEST(FetchTest, SupportsNamedArgumentsAndRejectsDuplicateBindings)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(rows,
                    database.fetch<FetchId>("SELECT :value AS id WHERE :enabled",
                                            sqlpp::arg("enabled", true),
                                            sqlpp::arg("value", 42)));
    ASSERT_EQ(rows.size(), 1);
    EXPECT_EQ(rows[0].id, 42);

    auto duplicate = database.fetch<FetchId>(
        "SELECT :a AS id WHERE :b", sqlpp::arg("a", 1), sqlpp::arg(":a", 2));
    ASSERT_FALSE(duplicate);
    EXPECT_EQ(duplicate.error().kind, sqlpp::ErrorKind::duplicate_parameter);
    EXPECT_EQ(duplicate.error().context.parameter, 1);

    auto missing = database.fetch<FetchId>("SELECT ? AS id");
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().kind, sqlpp::ErrorKind::parameter_count_mismatch);
}

TEST(FetchTest, FetchesReturningAndRejectsCommandsBeforeExecution)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_TRUE(database.execute("CREATE TABLE numbers (id INTEGER)"));
    ASSERT_SQLPP_OK(rows,
                    database.fetch<FetchId>("INSERT INTO numbers VALUES (?) RETURNING id", 42));
    ASSERT_EQ(rows.size(), 1);
    EXPECT_EQ(rows[0].id, 42);

    auto command = database.fetch<FetchId>("INSERT INTO numbers VALUES (99)");
    ASSERT_FALSE(command);
    EXPECT_EQ(command.error().kind, sqlpp::ErrorKind::result_rows_required);
    auto mismatch =
        database.fetch<FetchId>("INSERT INTO numbers VALUES (99) RETURNING id AS wrong_name");
    ASSERT_FALSE(mismatch);
    EXPECT_EQ(mismatch.error().kind, sqlpp::ErrorKind::missing_column);
    ASSERT_SQLPP_OK(all, database.fetch<FetchId>("SELECT id FROM numbers"));
    ASSERT_EQ(all.size(), 1);
    EXPECT_EQ(all[0].id, 42);
}

TEST(FetchTest, RejectsLossyStorageCoercions)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    EXPECT_FALSE(database.fetch<FetchId>("SELECT 3.9 AS id"));
    struct Text
    {
        std::string value;
    };
    EXPECT_FALSE(database.fetch<Text>("SELECT 123 AS value"));
    EXPECT_FALSE(database.fetch<Text>("SELECT x'4142' AS value"));
    struct Binary
    {
        sqlpp::Blob value;
    };
    EXPECT_FALSE(database.fetch<Binary>("SELECT 'text' AS value"));
    struct Real
    {
        double value;
    };
    ASSERT_SQLPP_OK(numbers, database.fetch<Real>("SELECT 42 AS value"));
    EXPECT_DOUBLE_EQ(numbers[0].value, 42.0);
}

TEST(FetchTest, ReadsCharacterIntegersAndFullWidthBooleans)
{
    struct Numeric
    {
        char letter;
        bool enabled;
    };
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(
        rows, database.fetch<Numeric>("SELECT ? AS letter, 4294967296 AS enabled", char{'A'}));
    ASSERT_EQ(rows.size(), 1);
    EXPECT_EQ(rows[0].letter, 'A');
    EXPECT_TRUE(rows[0].enabled);
}

TEST(FetchTest, ReadsOwningBlobAndOptionalFields)
{
    struct Data
    {
        sqlpp::Blob bytes;
        std::optional<int> number;
    };
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    const sqlpp::Blob bytes{std::byte{0x00}, std::byte{0xFF}};
    ASSERT_SQLPP_OK(
        rows, database.fetch<Data>("SELECT ? AS bytes, ? AS number", bytes, std::optional<int>{7}));
    EXPECT_EQ(rows[0].bytes, bytes);
    EXPECT_EQ(rows[0].number, 7);
}

TEST(FetchTest, RejectsUnrepresentableBoundValues)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    auto huge =
        database.fetch<FetchId>("SELECT ? AS id", std::numeric_limits<std::uint64_t>::max());
    ASSERT_FALSE(huge);
    EXPECT_EQ(huge.error().kind, sqlpp::ErrorKind::adapter_conversion);
    EXPECT_EQ(huge.error().context.parameter, 1);

    if constexpr (std::numeric_limits<long double>::max_exponent >
                  std::numeric_limits<double>::max_exponent)
    {
        auto real =
            database.fetch<FetchId>("SELECT ? AS id", std::numeric_limits<long double>::max());
        ASSERT_FALSE(real);
        EXPECT_EQ(real.error().kind, sqlpp::ErrorKind::adapter_conversion);
    }
}
} // namespace
