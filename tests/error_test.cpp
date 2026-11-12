#include "test.hpp"

#include <limits>
#include <cstdio>
#include <memory>
#include <print>
#include <sstream>

struct RejectedValue
{
    int value;
};

template <>
struct sqlpp::sqlite_adapter<RejectedValue>
{
    static sqlpp::AdapterResult<RejectedValue> read(sqlite3_stmt*, int)
    {
        return std::unexpected(
            sqlpp::AdapterError::conversion_failure("identifier must be positive"));
    }
};

namespace
{
TEST(ErrorTest, SupportsStreamInsertion)
{
    const sqlpp::Error error{
        .kind = sqlpp::ErrorKind::adapter_conversion,
        .message = "custom adapter explanation",
        .context = {.operation = sqlpp::Operation::read},
    };
    std::ostringstream stream;
    stream << error << '\n';
    EXPECT_EQ(stream.str(), sqlpp::format_error(error) + '\n');
}

TEST(ErrorTest, SupportsStandardStringFormatting)
{
    const sqlpp::Error error{
        .kind = sqlpp::ErrorKind::unexpected_null,
        .message = "NULL",
    };
    const auto text = error.toString();
    EXPECT_EQ(sqlpp::format_error(error), text);
    EXPECT_EQ(std::format("{}", error), text);
    EXPECT_EQ(std::format("{:*>100}", error), std::format("{:*>100}", text));
    EXPECT_EQ(std::format("{:.12}", error), text.substr(0, 12));
}

TEST(ErrorTest, SupportsPrintln)
{
    const sqlpp::Error error{
        .kind = sqlpp::ErrorKind::unexpected_null,
        .message = "NULL",
    };
    const auto close_file = [](std::FILE* file) { std::fclose(file); };
    const std::unique_ptr<std::FILE, decltype(close_file)> file(std::tmpfile(), close_file);
    ASSERT_NE(file, nullptr);
    std::println(file.get(), "{}", error);
    std::rewind(file.get());
    std::string output;
    for (int ch; (ch = std::fgetc(file.get())) != EOF;)
        output += static_cast<char>(ch);
    EXPECT_EQ(std::ferror(file.get()), 0);
    EXPECT_EQ(output, sqlpp::format_error(error) + '\n');
}

TEST(ErrorTest, FormatsMinimalErrorWithoutEmptyContext)
{
    const sqlpp::Error error{
        .kind = sqlpp::ErrorKind::adapter_conversion,
        .message = "custom adapter explanation",
        .context = {.operation = sqlpp::Operation::read},
    };
    EXPECT_EQ(error.toString(),
              "sqlpp: read failed: custom adapter explanation\nKind: adapter conversion");
}

TEST(ErrorTest, FormatsStructuredFetchContext)
{
    const sqlpp::Error error{
        .kind = sqlpp::ErrorKind::adapter_conversion,
        .message = "Integer value 32768 cannot be represented as short",
        .context =
            {
                .operation = sqlpp::Operation::read,
                .sql = "SELECT age FROM users",
                .column = 0,
                .caller = sqlpp::Operation::fetch,
                .row = 3,
                .row_type = "User",
                .field = "age",
                .cpp_type = "short",
                .column_name = "age",
            },
    };
    EXPECT_EQ(error.toString(),
              "sqlpp: fetch<User> failed during read: Integer value 32768 cannot be represented as "
              "short\n"
              "Kind: adapter conversion\n"
              "Result row: 3 (one-based)\n"
              "Field: User::age\n"
              "C++ type: short\n"
              "SQL: SELECT age FROM users\n"
              "Column: \"age\" index 0 (zero-based)");
}

TEST(ErrorTest, PreservesCallerAcrossPrepareBindAndStepFailures)
{
    ASSERT_SQLPP_OK(db, sqlpp::Database::open(":memory:"));
    auto prepared = db.fetch<sqlpp_test::IdRow>("invalid SQL");
    ASSERT_FALSE(prepared);
    EXPECT_EQ(prepared.error().context.caller, sqlpp::Operation::fetch);
    EXPECT_EQ(prepared.error().context.operation, sqlpp::Operation::prepare);
    EXPECT_TRUE(prepared.error().context.row_type.contains("IdRow"));
    EXPECT_FALSE(prepared.error().context.row);

    auto bound = db.fetch<sqlpp_test::IdRow>("SELECT ? AS id");
    ASSERT_FALSE(bound);
    EXPECT_EQ(bound.error().context.caller, sqlpp::Operation::fetch);
    EXPECT_EQ(bound.error().context.operation, sqlpp::Operation::bind);
    EXPECT_TRUE(bound.error().context.row_type.contains("IdRow"));
    EXPECT_FALSE(bound.error().context.row);

    ASSERT_TRUE(db.execute("CREATE TABLE items (id INTEGER UNIQUE)"));
    ASSERT_TRUE(db.execute("INSERT INTO items VALUES (1)"));
    const auto line = std::source_location::current().line() + 1;
    auto stepped = db.execute("INSERT INTO items VALUES (?)", 1);
    ASSERT_FALSE(stepped);
    EXPECT_EQ(stepped.error().context.caller, sqlpp::Operation::execute);
    EXPECT_EQ(stepped.error().context.operation, sqlpp::Operation::step);
    EXPECT_EQ(stepped.error().context.location.line(), line);
    EXPECT_TRUE(sqlpp::format_error(stepped.error()).contains("execute failed during step"));
}

TEST(ErrorTest, OwnsDiagnosticContextAfterDatabaseIsDestroyed)
{
    const auto error = []
    {
        auto db = sqlpp::Database::open(":memory:");
        return db->fetch<sqlpp_test::IdRow>("SELECT 1 AS id UNION ALL SELECT 'bad'").error();
    }();
    EXPECT_EQ(error.message, "Expected SQLite INTEGER, got TEXT");
    EXPECT_EQ(error.context.row, 2);
    EXPECT_EQ(error.context.field, "id");
    EXPECT_EQ(error.context.column_name, "id");
    EXPECT_EQ(error.context.cpp_type, "int");
    EXPECT_TRUE(sqlpp::format_error(error).contains("Field: sqlpp_test::IdRow::id"));
}

TEST(ErrorTest, NamesRejectedParametersAndTheirTypes)
{
    ASSERT_SQLPP_OK(db, sqlpp::Database::open(":memory:"));
    auto result = db.execute("CREATE TABLE items AS SELECT :number AS id",
                             sqlpp::arg("number", std::numeric_limits<std::uint64_t>::max()));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().context.parameter, 1);
    EXPECT_EQ(result.error().context.parameter_name, ":number");
    EXPECT_EQ(result.error().context.cpp_type, sqlpp::utils::type_name<std::uint64_t>());
    EXPECT_EQ(result.error().context.caller, sqlpp::Operation::execute);
    EXPECT_EQ(result.error().context.operation, sqlpp::Operation::bind);
    EXPECT_TRUE(
        sqlpp::format_error(result.error()).contains("Parameter: 1 (one-based) \":number\""));
}

TEST(ErrorTest, PreservesCustomAdapterExplanation)
{
    struct Record
    {
        RejectedValue id;
    };
    ASSERT_SQLPP_OK(db, sqlpp::Database::open(":memory:"));
    auto rows = db.fetch<Record>("SELECT -1 AS id");
    ASSERT_FALSE(rows);
    EXPECT_EQ(rows.error().message, "identifier must be positive");
    EXPECT_EQ(rows.error().context.field, "id");
    EXPECT_EQ(rows.error().context.cpp_type, "RejectedValue");
    EXPECT_EQ(rows.error().context.row, 1);
    EXPECT_TRUE(sqlpp::format_error(rows.error()).contains("identifier must be positive"));
}

TEST(ErrorTest, LabelsFailedStepAsAttemptedRow)
{
    const sqlpp::Error error{
        .kind = sqlpp::ErrorKind::sqlite_failure,
        .sqlite_code = SQLITE_ERROR,
        .message = "integer overflow",
        .context = {.operation = sqlpp::Operation::step,
                    .caller = sqlpp::Operation::fetch,
                    .row = 2},
    };
    const auto formatted = sqlpp::format_error(error);
    EXPECT_TRUE(formatted.contains("Attempted result row: 2 (one-based)"));
    EXPECT_TRUE(formatted.contains("SQLite code: 1 (SQL logic error)"));
}
} // namespace
