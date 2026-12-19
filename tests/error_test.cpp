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
    static sqlpp::AdapterResult<RejectedValue> read(sqlite3_stmt*, int, int)
    {
        return std::unexpected(
            sqlpp::AdapterError::conversionFailure("identifier must be positive"));
    }
};

namespace
{
TEST(ErrorTest, SupportsStreamInsertion)
{
    const sqlpp::Error ERROR{sqlpp::ErrorData{
        .kind = sqlpp::ErrorKind::adapterConversion,
        .message = "custom adapter explanation",
        .context = {.operation = sqlpp::Operation::read},
    }};
    std::ostringstream stream;
    stream << ERROR << '\n';
    EXPECT_EQ(stream.str(), sqlpp::formatError(ERROR) + '\n');
}

TEST(ErrorTest, SupportsStandardStringFormatting)
{
    const sqlpp::Error ERROR{sqlpp::ErrorData{
        .kind = sqlpp::ErrorKind::unexpectedNull,
        .message = "NULL",
    }};
    const auto TEXT = ERROR.toString();
    EXPECT_EQ(sqlpp::formatError(ERROR), TEXT);
    EXPECT_EQ(std::format("{}", ERROR), TEXT);
    EXPECT_EQ(std::format("{:*>100}", ERROR), std::format("{:*>100}", TEXT));
    EXPECT_EQ(std::format("{:.12}", ERROR), TEXT.substr(0, 12));
}

TEST(ErrorTest, SupportsPrintln)
{
    const sqlpp::Error ERROR{sqlpp::ErrorData{
        .kind = sqlpp::ErrorKind::unexpectedNull,
        .message = "NULL",
    }};
    const auto CLOSE_FILE = [](std::FILE* file) { std::fclose(file); };
    const std::unique_ptr<std::FILE, decltype(CLOSE_FILE)> FILE(std::tmpfile(), CLOSE_FILE);
    ASSERT_NE(FILE, nullptr);
    std::println(FILE.get(), "{}", ERROR);
    std::rewind(FILE.get());
    std::string output;
    for (int ch; (ch = std::fgetc(FILE.get())) != EOF;)
        output += static_cast<char>(ch);
    EXPECT_EQ(std::ferror(FILE.get()), 0);
    EXPECT_EQ(output, sqlpp::formatError(ERROR) + '\n');
}

TEST(ErrorTest, FormatsMinimalErrorWithoutEmptyContext)
{
    const sqlpp::Error ERROR{sqlpp::ErrorData{
        .kind = sqlpp::ErrorKind::adapterConversion,
        .message = "custom adapter explanation",
        .context = {.operation = sqlpp::Operation::read},
    }};
    EXPECT_EQ(ERROR.toString(),
              "sqlpp: read failed: custom adapter explanation\nKind: adapter conversion");
}

TEST(ErrorTest, FormatsStructuredFetchContext)
{
    const sqlpp::Error ERROR{sqlpp::ErrorData{
        .kind = sqlpp::ErrorKind::adapterConversion,
        .message = "Integer value 32768 cannot be represented as short",
        .context =
            {
                .operation = sqlpp::Operation::read,
                .sql = "SELECT age FROM users",
                .column = 0,
                .caller = sqlpp::Operation::fetch,
                .row = 3,
                .rowType = "User",
                .field = "age",
                .cppType = "short",
                .columnName = "age",
            },
    }};
    EXPECT_EQ(ERROR.toString(),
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
    EXPECT_EQ(prepared.error().context().caller, sqlpp::Operation::fetch);
    EXPECT_EQ(prepared.error().context().operation, sqlpp::Operation::prepare);
    EXPECT_TRUE(prepared.error().context().rowType.contains("IdRow"));
    EXPECT_FALSE(prepared.error().context().row);

    auto bound = db.fetch<sqlpp_test::IdRow>("SELECT ? AS id");
    ASSERT_FALSE(bound);
    EXPECT_EQ(bound.error().context().caller, sqlpp::Operation::fetch);
    EXPECT_EQ(bound.error().context().operation, sqlpp::Operation::bind);
    EXPECT_TRUE(bound.error().context().rowType.contains("IdRow"));
    EXPECT_FALSE(bound.error().context().row);

    ASSERT_TRUE(db.execute("CREATE TABLE items (id INTEGER UNIQUE)"));
    ASSERT_TRUE(db.execute("INSERT INTO items VALUES (1)"));
    const auto LINE = std::source_location::current().line() + 1;
    auto stepped = db.execute("INSERT INTO items VALUES (?)", 1);
    ASSERT_FALSE(stepped);
    EXPECT_EQ(stepped.error().context().caller, sqlpp::Operation::execute);
    EXPECT_EQ(stepped.error().context().operation, sqlpp::Operation::step);
    EXPECT_EQ(stepped.error().context().location.line(), LINE);
    EXPECT_TRUE(sqlpp::formatError(stepped.error()).contains("execute failed during step"));
}

TEST(ErrorTest, OwnsDiagnosticContextAfterDatabaseIsDestroyed)
{
    const auto ERROR = []
    {
        auto db = sqlpp::Database::open(":memory:");
        return db->fetch<sqlpp_test::IdRow>("SELECT 1 AS id UNION ALL SELECT 'bad'").error();
    }();
    EXPECT_EQ(ERROR.message(), "Expected SQLite INTEGER, got TEXT");
    EXPECT_EQ(ERROR.context().row, 2);
    EXPECT_EQ(ERROR.context().field, "id");
    EXPECT_EQ(ERROR.context().columnName, "id");
    EXPECT_EQ(ERROR.context().cppType, "int");
    EXPECT_TRUE(sqlpp::formatError(ERROR).contains("Field: sqlpp_test::IdRow::id"));
}

TEST(ErrorTest, NamesRejectedParametersAndTheirTypes)
{
    ASSERT_SQLPP_OK(db, sqlpp::Database::open(":memory:"));
    auto result = db.execute("CREATE TABLE items AS SELECT :number AS id",
                             sqlpp::arg("number", std::numeric_limits<std::uint64_t>::max()));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().context().parameter, 1);
    EXPECT_EQ(result.error().context().parameterName, ":number");
    EXPECT_EQ(result.error().context().cppType, sqlpp::utils::typeName<std::uint64_t>());
    EXPECT_EQ(result.error().context().caller, sqlpp::Operation::execute);
    EXPECT_EQ(result.error().context().operation, sqlpp::Operation::bind);
    EXPECT_TRUE(
        sqlpp::formatError(result.error()).contains("Parameter: 1 (one-based) \":number\""));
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
    EXPECT_EQ(rows.error().message(), "identifier must be positive");
    EXPECT_EQ(rows.error().context().field, "id");
    EXPECT_EQ(rows.error().context().cppType, "RejectedValue");
    EXPECT_EQ(rows.error().context().row, 1);
    EXPECT_TRUE(sqlpp::formatError(rows.error()).contains("identifier must be positive"));
}

TEST(ErrorTest, LabelsFailedStepAsAttemptedRow)
{
    const sqlpp::Error ERROR{sqlpp::ErrorData{
        .kind = sqlpp::ErrorKind::sqliteFailure,
        .sqliteCode = SQLITE_ERROR,
        .message = "integer overflow",
        .context = {.operation = sqlpp::Operation::step,
                    .caller = sqlpp::Operation::fetch,
                    .row = 2},
    }};
    const auto FORMATTED = sqlpp::formatError(ERROR);
    EXPECT_TRUE(FORMATTED.contains("Attempted result row: 2 (one-based)"));
    EXPECT_TRUE(FORMATTED.contains("SQLite code: 1 (SQL logic error)"));
}
} // namespace
