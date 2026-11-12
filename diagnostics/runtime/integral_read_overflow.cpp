#include <sqlpp.hpp>

#include <cstdint>
#include <cstdio>
#include <print>
#include <utility>

int main()
{
    auto database = sqlpp::Database::open(":memory:");
    if (!database)
    {
        std::println(stderr, "{}", database.error());
        return 1;
    }

    const std::int32_t NUMBER = 32768;
    auto statement = database->query("SELECT ?", NUMBER);
    if (!statement)
    {
        std::println(stderr, "{}", statement.error());
        return 1;
    }

    auto stepped = statement->step();
    if (!stepped)
    {
        std::println(stderr, "{}", stepped.error());
        return 1;
    }
    if (!*stepped)
    {
        std::println(stderr, "Expected one row");
        return 1;
    }

    auto row = statement->currentRow();
    if (!row)
    {
        std::println(stderr, "{}", row.error());
        return 1;
    }

    auto value = row->get<std::int16_t>(0);

    if (value)
    {
        std::println(stderr, "Expected integer conversion to fail");
        return 1;
    }

    std::println(stderr, "{}", value.error());
}
