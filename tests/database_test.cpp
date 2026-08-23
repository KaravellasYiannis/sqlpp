#include "test.hpp"

#include <sqlpp/database.hpp>

#include <cstdint>
#include <type_traits>
#include <utility>

namespace
{

void test_open_and_move_database()
{
    auto source = sqlpp_test::open_memory_database();
    SQLPP_CHECK(source.native_handle() != nullptr);

    sqlpp::Database destination = std::move(source);
    SQLPP_CHECK(destination.native_handle() != nullptr);
    SQLPP_CHECK(source.native_handle() == nullptr);
}

void test_prepare_exactly_one_statement()
{
    auto database = sqlpp_test::open_memory_database();

    SQLPP_REQUIRE(database.prepare("SELECT 1"));
    SQLPP_REQUIRE(database.prepare("SELECT 1; -- trailing comment"));

    SQLPP_CHECK(!database.prepare(""));
    SQLPP_CHECK(!database.prepare("  \n\t"));

    auto multiple = database.prepare("SELECT 1; SELECT 2");
    SQLPP_CHECK(!multiple);
    SQLPP_CHECK(
        multiple.error().message
        == "Expected exactly one SQL statement");
}

void test_execute_reports_sql_errors()
{
    auto database = sqlpp_test::open_memory_database();

    SQLPP_CHECK(database.execute(
        "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT NOT NULL)"));

    auto invalid = database.execute("not valid sql");
    SQLPP_CHECK(!invalid);
    SQLPP_CHECK(invalid.error().code != SQLITE_OK);
    SQLPP_CHECK(!invalid.error().message.empty());
    SQLPP_CHECK(invalid.error().context.operation == "prepare");
}

void test_execute_requires_all_parameters()
{
    auto database = sqlpp_test::open_memory_database();

    auto result = database.execute("SELECT ?");

    SQLPP_CHECK(!result);
    SQLPP_CHECK(result.error().code == SQLITE_RANGE);
    SQLPP_CHECK(result.error().context.operation == "bind");
}

void test_execute_rejects_rows_before_stepping()
{
    auto database = sqlpp_test::open_memory_database();
    SQLPP_CHECK(database.execute(
        "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT NOT NULL)"));

    auto returning = database.execute(
        "INSERT INTO users(name) VALUES ('Alice') RETURNING id");

    SQLPP_CHECK(!returning);
    SQLPP_CHECK(returning.error().code == SQLITE_MISUSE);
    SQLPP_CHECK(returning.error().context.operation == "execute");

    auto count_query = SQLPP_REQUIRE(database.query("SELECT COUNT(*) FROM users"));
    SQLPP_CHECK(SQLPP_REQUIRE(count_query.step()));
    auto row = SQLPP_REQUIRE(count_query.current_row());
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::int64_t>(0)) == 0);
}

static_assert(!std::is_default_constructible_v<sqlpp::Database>);
static_assert(!std::is_copy_constructible_v<sqlpp::Database>);
static_assert(std::is_move_constructible_v<sqlpp::Database>);

} // namespace

int main()
{
    test_open_and_move_database();
    test_prepare_exactly_one_statement();
    test_execute_reports_sql_errors();
    test_execute_requires_all_parameters();
    test_execute_rejects_rows_before_stepping();
}
