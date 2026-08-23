#include <sqlpp/database.hpp>

#include <cstdint>
#include <iostream>
#include <utility>

int main()
{
    auto database = sqlpp::Database::open(":memory:");
    if (!database)
    {
        std::cerr << sqlpp::format_error(database.error()) << '\n';
        return 1;
    }

    const std::int32_t number = 32768;
    auto statement = database->query("SELECT ?", number);
    if (!statement)
    {
        std::cerr << sqlpp::format_error(statement.error()) << '\n';
        return 1;
    }

    auto stepped = statement->step();
    if (!stepped)
    {
        std::cerr << sqlpp::format_error(stepped.error()) << '\n';
        return 1;
    }
    if (!*stepped)
    {
        std::cerr << "Expected one row\n";
        return 1;
    }

    auto row = statement->current_row();
    if (!row)
    {
        std::cerr << sqlpp::format_error(row.error()) << '\n';
        return 1;
    }

    auto value = row->get<std::int16_t>(0);

    if (value)
    {
        std::cerr << "Expected integer conversion to fail\n";
        return 1;
    }

    std::cerr << sqlpp::format_error(value.error()) << '\n';
}
