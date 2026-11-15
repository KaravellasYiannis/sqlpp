#include "sqlpp.hpp"

#include <cstdio>
#include <print>

// Decode one row at a time instead of collecting a vector.
sqlpp::Result<void>
printNames(sqlpp::Database& db)
{
    auto statement = db.query("SELECT ? AS name UNION ALL SELECT ?", "Ada", "Grace");
    if (!statement) return std::unexpected(std::move(statement.error()));

    while (true)
    {
        auto next = statement->step();
        if (!next) return std::unexpected(std::move(next.error()));
        if (!*next) break;

        auto row = statement->currentRow();
        if (!row) return std::unexpected(std::move(row.error()));
        auto name = row->get<std::string>(0);
        if (!name) return std::unexpected(std::move(name.error()));
        std::println("{}", *name);
    }
    return {};
}

int
main()
{
    auto db = sqlpp::Database::open(":memory:");
    if (!db)
    {
        std::println(stderr, "{}", db.error());
        return 1;
    }
    auto report = printNames(*db);
    if (!report)
    {
        std::println(stderr, "{}", report.error());
        return 1;
    }
}
