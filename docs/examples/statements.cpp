#include "sqlpp.hpp"

#include <cstdio>
#include <iostream>
#include <print>

// Process a report one row at a time without collecting every task in a vector.
sqlpp::Result<void>
print_overdue_tasks(sqlpp::Database& db)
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

        auto row = statement->current_row();
        if (!row) return std::unexpected(std::move(row.error()));
        auto id = row->get<std::int64_t>(0);
        if (!id) return std::unexpected(std::move(id.error()));
        auto title = row->get<std::string>(1);
        if (!title) return std::unexpected(std::move(title.error()));
        auto due_date = row->get<std::string>(2);
        if (!due_date) return std::unexpected(std::move(due_date.error()));
        std::cout << *due_date << " — #" << *id << ": " << *title << '\n';
    }
    return {};
}

int
main(int argc, char** argv)
{
    const std::string_view path = argc > 1 ? argv[1] : "tasks.sqlite";
    auto db = sqlpp::Database::open(path);
    if (!db)
    {
        std::println(stderr, "{}", db.error());
        return 1;
    }
    auto report = print_overdue_tasks(*db);
    if (!report)
    {
        std::println(stderr, "{}", report.error());
        return 1;
    }
}
