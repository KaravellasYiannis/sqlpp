#include "sqlpp.hpp"

#include <cstdio>
#include <iostream>
#include <print>

struct Task
{
    std::int64_t id;
    std::string title;
    std::optional<std::string> due_date;
};

sqlpp::Result<void>
add_task_and_list_open_tasks(sqlpp::Database& db)
{
    auto schema =
        db.execute("CREATE TABLE IF NOT EXISTS tasks ("
                   "id INTEGER PRIMARY KEY, project_id INTEGER NOT NULL, title TEXT NOT NULL, "
                   "due_date TEXT, priority INTEGER NOT NULL DEFAULT 1, "
                   "completed INTEGER NOT NULL DEFAULT 0)");
    if (!schema) return std::unexpected(std::move(schema.error()));

    // In an application, these values would come from the task creation form.
    const std::int64_t project_id = 1;
    const std::string title = "Review the website accessibility audit";
    const std::optional<std::string> due_date = std::nullopt;
    auto added =
        db.execute("INSERT INTO tasks (project_id, title, due_date, priority) VALUES (?, ?, ?, ?)",
                   project_id,
                   title,
                   due_date,
                   2);
    if (!added) return std::unexpected(std::move(added.error()));

    auto tasks = db.fetch<Task>("SELECT id, title, due_date FROM tasks "
                                "WHERE project_id = ? AND completed = ? ORDER BY due_date, id",
                                project_id,
                                false);
    if (!tasks) return std::unexpected(std::move(tasks.error()));

    for (const auto& task : *tasks)
        std::cout << task.id << ": " << task.title << " (" << task.due_date.value_or("no deadline")
                  << ")\n";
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
    auto result = add_task_and_list_open_tasks(*db);
    if (!result)
    {
        std::println(stderr, "{}", result.error());
        return 1;
    }
}
