#include "sqlpp.hpp"

#include <cstdio>
#include <print>

struct Greeting
{
    std::string message;
};

int
main()
{
    auto db = sqlpp::Database::open("app.sqlite");
    if (!db)
    {
        std::println(stderr, "{}", db.error());
        return 1;
    }

    auto rows = db->fetch<Greeting>("SELECT ? AS message", "Hello, sqlpp!");
    if (!rows)
    {
        std::println(stderr, "{}", rows.error());
        return 1;
    }

    for (const auto& row : *rows)
        std::println("{}", row.message);
} // The database closes automatically when db leaves scope, including on early returns.
