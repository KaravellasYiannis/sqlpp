#include "test.hpp"

#include <sqlpp/database.hpp>

#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

namespace
{

void test_step_completion_and_reset()
{
    auto database = sqlpp_test::open_memory_database();
    auto statement = SQLPP_REQUIRE(database.prepare("SELECT ?"));
    SQLPP_CHECK(statement.bind(1, 42));

    SQLPP_CHECK(SQLPP_REQUIRE(statement.step()));
    auto first_row = SQLPP_REQUIRE(statement.current_row());
    SQLPP_CHECK(SQLPP_REQUIRE(first_row.get<std::int64_t>(0)) == 42);
    SQLPP_CHECK(!SQLPP_REQUIRE(statement.step()));

    SQLPP_CHECK(statement.reset());
    SQLPP_CHECK(SQLPP_REQUIRE(statement.step()));
    auto repeated_row = SQLPP_REQUIRE(statement.current_row());
    SQLPP_CHECK(SQLPP_REQUIRE(repeated_row.get<std::int64_t>(0)) == 42);

    SQLPP_CHECK(statement.reset());
    SQLPP_CHECK(statement.clear_bindings());
    SQLPP_CHECK(SQLPP_REQUIRE(statement.step()));
    auto cleared_row = SQLPP_REQUIRE(statement.current_row());
    auto cleared = SQLPP_REQUIRE(
        cleared_row.get<std::optional<std::int64_t>>(0));
    SQLPP_CHECK(!cleared.has_value());
}

void test_statement_outlives_database_wrapper()
{
    auto make_statement = []
    {
        auto database = sqlpp_test::open_memory_database();
        return SQLPP_REQUIRE(database.prepare("SELECT 33"));
    };

    auto statement = make_statement();
    SQLPP_CHECK(SQLPP_REQUIRE(statement.step()));
    auto row = SQLPP_REQUIRE(statement.current_row());
    SQLPP_CHECK(SQLPP_REQUIRE(row.get<std::int64_t>(0)) == 33);
}

void test_move_statement()
{
    auto database = sqlpp_test::open_memory_database();
    auto source = SQLPP_REQUIRE(database.prepare("SELECT 7"));

    sqlpp::Statement destination = std::move(source);
    SQLPP_CHECK(destination.native_handle() != nullptr);
    SQLPP_CHECK(source.native_handle() == nullptr);
    SQLPP_CHECK(SQLPP_REQUIRE(destination.step()));
}

static_assert(!std::is_default_constructible_v<sqlpp::Statement>);
static_assert(!std::is_copy_constructible_v<sqlpp::Statement>);
static_assert(std::is_move_constructible_v<sqlpp::Statement>);

} // namespace

int main()
{
    test_step_completion_and_reset();
    test_statement_outlives_database_wrapper();
    test_move_statement();
}
