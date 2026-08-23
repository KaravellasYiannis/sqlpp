#include "test.hpp"

#include <sqlpp/database.hpp>

#include <cstdint>
#include <limits>
#include <source_location>
#include <string>
#include <string_view>

namespace
{

void test_bind_by_index()
{
    auto database = sqlpp_test::open_memory_database();
    auto statement = SQLPP_REQUIRE(database.prepare("SELECT ?, ?"));

    SQLPP_CHECK(statement.parameter_count() == 2);
    SQLPP_CHECK(!statement.bind(0, 42));
    SQLPP_CHECK(!statement.bind(3, 42));
    SQLPP_CHECK(statement.bind(1, 42));
    SQLPP_CHECK(statement.bind(2, "indexed"));

    SQLPP_CHECK(SQLPP_REQUIRE(statement.step()));
    auto row = SQLPP_REQUIRE(statement.current_row());
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::int64_t>(0)) == 42);
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::string>(1)) == "indexed");
}

void test_named_binding()
{
    auto database = sqlpp_test::open_memory_database();
    const std::int64_t number = 5'000'000'000;
    const std::string name = "Alice";

    auto query = SQLPP_REQUIRE(database.query(
        "SELECT :number, :name, :active",
        sqlpp::arg("number", number),
        sqlpp::arg("name", name),
        sqlpp::arg("active", true)));

    SQLPP_CHECK(SQLPP_REQUIRE(query.step()));
    auto row = SQLPP_REQUIRE(query.current_row());
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::int64_t>(0)) == number);
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::string>(1)) == name);
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<bool>(2)));
}

void test_unknown_named_parameter()
{
    auto database = sqlpp_test::open_memory_database();
    auto statement = SQLPP_REQUIRE(database.prepare("SELECT :known"));

    auto result = statement.bind("missing", 1);
    SQLPP_CHECK(!result);
    SQLPP_CHECK(result.error().code == SQLITE_RANGE);
    SQLPP_CHECK(result.error().message == "Unknown SQL parameter: :missing");
}

void test_text_representations_and_empty_text()
{
    auto database = sqlpp_test::open_memory_database();
    auto statement = SQLPP_REQUIRE(database.prepare(
        "SELECT ?, ?, ?, typeof(?), length(?)"));

    const std::string owned = "owned";
    const std::string_view viewed = "viewed";
    const std::string_view empty;

    SQLPP_CHECK(statement.bind(1, owned));
    SQLPP_CHECK(statement.bind(2, viewed));
    SQLPP_CHECK(statement.bind(3, "literal"));
    SQLPP_CHECK(statement.bind(4, empty));
    SQLPP_CHECK(statement.bind(5, empty));
    SQLPP_CHECK(SQLPP_REQUIRE(statement.step()));

    auto row = SQLPP_REQUIRE(statement.current_row());
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::string>(0)) == "owned");
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::string>(1)) == "viewed");
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::string>(2)) == "literal");
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::string>(3)) == "text");
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::int64_t>(4)) == 0);
}

void test_unsigned_integer_boundaries()
{
    auto database = sqlpp_test::open_memory_database();
    auto statement = SQLPP_REQUIRE(database.prepare("SELECT ?"));

    const auto maximum = static_cast<std::uint64_t>(
        std::numeric_limits<std::int64_t>::max());
    SQLPP_CHECK(statement.bind(1, maximum));
    SQLPP_CHECK(SQLPP_REQUIRE(statement.step()));
    auto row = SQLPP_REQUIRE(statement.current_row());
    SQLPP_CHECK(
        SQLPP_REQUIRE(row.get<std::int64_t>(0))
        == std::numeric_limits<std::int64_t>::max());

    SQLPP_CHECK(statement.reset());
    const auto location = std::source_location::current();
    auto overflow = statement.bind(
        1, maximum + 1, {.location = location});
    SQLPP_CHECK(!overflow);
    SQLPP_CHECK(overflow.error().code == SQLITE_TOOBIG);
    SQLPP_CHECK(
        overflow.error().context.location.line() == location.line());
    SQLPP_CHECK(overflow.error().context.parameter == 1);
    SQLPP_CHECK(
        overflow.error().message.contains(std::to_string(maximum + 1)));
}

void test_positional_execute_and_query()
{
    auto database = sqlpp_test::open_memory_database();
    SQLPP_CHECK(database.execute(
        "CREATE TABLE users (name TEXT, age INTEGER, active INTEGER)"));
    SQLPP_CHECK(database.execute(
        "INSERT INTO users VALUES (?, ?, ?)",
        "Alice",
        28,
        true));

    auto query = SQLPP_REQUIRE(database.query(
        "SELECT name, age, active FROM users WHERE name = ?",
        "Alice"));
    SQLPP_CHECK(SQLPP_REQUIRE(query.step()));
    auto row = SQLPP_REQUIRE(query.current_row());
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::string>(0)) == "Alice");
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::int64_t>(1)) == 28);
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<bool>(2)));
}

void test_argument_count_validation()
{
    auto database = sqlpp_test::open_memory_database();

    auto too_few = database.query("SELECT ?, ?", 1);
    SQLPP_CHECK(!too_few);
    SQLPP_CHECK(too_few.error().code == SQLITE_RANGE);
    SQLPP_CHECK(
        too_few.error().message
        == "Expected 2 SQL parameter(s), received 1");

    auto too_many = database.query("SELECT ?", 1, 2);
    SQLPP_CHECK(!too_many);
    SQLPP_CHECK(too_many.error().code == SQLITE_RANGE);
}

} // namespace

int main()
{
    test_bind_by_index();
    test_named_binding();
    test_unknown_named_parameter();
    test_text_representations_and_empty_text();
    test_unsigned_integer_boundaries();
    test_positional_execute_and_query();
    test_argument_count_validation();
}
