#include "sqlpp.hpp"

#include <cstdio>
#include <iostream>
#include <print>

// Process a report one row at a time without collecting every task in a vector.
sqlpp::Result<void>
printOverdueTasks(sqlpp::Database& db)
{
    auto statement =
        db.query("SELECT id, title, due_date FROM tasks "
                 "WHERE completed = ? AND due_date < date('now') ORDER BY due_date, id",
                 false);
    if (!statement) return std::unexpected(std::move(statement.error()));

    while (true)
    {
        auto next = statement->step();
        if (!next) return std::unexpected(std::move(next.error()));
        if (!*next) break;

        auto row = statement->currentRow();
        if (!row) return std::unexpected(std::move(row.error()));
        auto id = row->get<std::int64_t>(0);
        if (!id) return std::unexpected(std::move(id.error()));
        auto title = row->get<std::string>(1);
        if (!title) return std::unexpected(std::move(title.error()));
        auto dueDate = row->get<std::string>(2);
        if (!dueDate) return std::unexpected(std::move(dueDate.error()));
        std::cout << *dueDate << " — #" << *id << ": " << *title << '\n';
    }
    return {};
}

int
main(int argc, char** argv)
{
    const std::string_view PATH = argc > 1 ? argv[1] : "tasks.sqlite";
    auto db = sqlpp::Database::open(PATH);
    if (!db)
    {
        std::println(stderr, "{}", db.error());
        return 1;
    }
    auto report = printOverdueTasks(*db);
    if (!report)
    {
        std::println(stderr, "{}", report.error());
        return 1;
    }
}
