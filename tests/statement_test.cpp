#include <sqlpp/database.hpp>

#include "test.hpp"
#include <cstdint>
#include <string_view>

int
main()
{
    auto database = sqlpp::Database::open(":memory:");
    SQLPP_CHECK(database);
    SQLPP_CHECK(database->execute("CREATE TABLE values_table (number INTEGER, "
                                  "ratio REAL, text TEXT, nullable TEXT)"));

    const std::int64_t number = 5'000'000'000;
    const double ratio = 1.5;
    const std::string_view text = "hello";
    SQLPP_CHECK(database->execute(
        "INSERT INTO values_table VALUES (:number, :ratio, :text, :nullable)",
        sqlpp::arg("number", number), sqlpp::arg("ratio", ratio),
        sqlpp::arg("text", text), sqlpp::arg("nullable", nullptr)));

    auto query = database->query("SELECT number, ratio, text, nullable FROM "
                                 "values_table WHERE number = :number",
                                 sqlpp::arg("number", number));
    SQLPP_CHECK(query);
    SQLPP_CHECK(query->column_count() == 4);

    auto row = query->step();
    SQLPP_CHECK(row && *row);
    SQLPP_CHECK(query->column_int64(0) == number);
    SQLPP_CHECK(query->column_double(1) == ratio);
    SQLPP_CHECK(query->column_text(2) == text);
    SQLPP_CHECK(query->column_is_null(3));
    SQLPP_CHECK(query->column_name(0) == "number");

    auto finished = query->step();
    SQLPP_CHECK(finished && !*finished);
    SQLPP_CHECK(query->reset());

    auto missing = query->bind("missing", std::int32_t{1});
    SQLPP_CHECK(!missing);
    SQLPP_CHECK(missing.error().code == SQLITE_RANGE);

    auto make_surviving_statement = []()
    {
        auto temporary_database = sqlpp::Database::open(":memory:");
        SQLPP_CHECK(temporary_database);
        return temporary_database->prepare("SELECT 33");
    };

    auto surviving_statement = make_surviving_statement();
    SQLPP_CHECK(surviving_statement);

    auto surviving_row = surviving_statement->step();
    SQLPP_CHECK(surviving_row && *surviving_row);
    SQLPP_CHECK(surviving_statement->column_int64(0) == 33);

    static_assert(!std::is_default_constructible_v<sqlpp::Statement>);
    static_assert(!std::is_copy_constructible_v<sqlpp::Statement>);
    static_assert(std::is_move_constructible_v<sqlpp::Statement>);
}
