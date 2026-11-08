#include "sqlpp.hpp"

#include <cstdio>
#include <iostream>
#include <print>

enum class Priority : int
{
    low = 0,
    normal = 1,
    high = 2
};

template <>
struct sqlpp::sqlite_adapter<Priority>
{
    static sqlpp::AdapterResult<void> bind(sqlite3_stmt* statement, int index, Priority priority)
    {
        switch (priority)
        {
        case Priority::low:
        case Priority::normal:
        case Priority::high:
            return sqlpp::sqlite_adapter<int>::bind(statement, index, static_cast<int>(priority));
        }
        return std::unexpected(sqlpp::AdapterError::conversion_failure("Unknown task priority"));
    }

    static sqlpp::AdapterResult<Priority> read(sqlite3_stmt* statement, int column)
    {
        auto value = sqlpp::sqlite_adapter<int>::read(statement, column);
        if (!value) return std::unexpected(std::move(value.error()));
        switch (*value)
        {
        case 0:
            return Priority::low;
        case 1:
            return Priority::normal;
        case 2:
            return Priority::high;
        default:
            return std::unexpected(
                sqlpp::AdapterError::conversion_failure("Unknown task priority"));
        }
    }
};

struct Task
{
    std::int64_t id;
    std::string title;
    Priority priority;
};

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
    auto tasks = db->fetch<Task>(
        "SELECT id, title, priority FROM tasks WHERE priority = ? AND completed = ? ORDER BY id",
        Priority::high,
        false);
    if (!tasks)
    {
        std::println(stderr, "{}", tasks.error());
        return 1;
    }
    for (const auto& task : *tasks)
        std::cout << '#' << task.id << ": " << task.title << '\n';
}
