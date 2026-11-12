#include "sqlpp.hpp"

#include <cstdio>
#include <iostream>
#include <print>

struct Task
{
    std::int64_t id;
    std::string title;
    std::optional<std::string> dueDate;
};

sqlpp::Result<void>
addTaskAndListOpenTasks(sqlpp::Database& db)
{
    auto schema =
        db.execute("CREATE TABLE IF NOT EXISTS tasks ("
                   "id INTEGER PRIMARY KEY, project_id INTEGER NOT NULL, title TEXT NOT NULL, "
                   "due_date TEXT, priority INTEGER NOT NULL DEFAULT 1, "
                   "completed INTEGER NOT NULL DEFAULT 0)");
    if (!schema) return std::unexpected(std::move(schema.error()));

    // In an application, these values would come from the task creation form.
    const std::int64_t PROJECT_ID = 1;
    const std::string TITLE = "Review the website accessibility audit";
    const std::optional<std::string> DUE_DATE = std::nullopt;
    auto added =
        db.execute("INSERT INTO tasks (project_id, title, due_date, priority) VALUES (?, ?, ?, ?)",
                   PROJECT_ID,
                   TITLE,
                   DUE_DATE,
                   2);
    if (!added) return std::unexpected(std::move(added.error()));

    auto tasks = db.fetch<Task>("SELECT id, title, due_date AS dueDate FROM tasks "
                                "WHERE project_id = ? AND completed = ? ORDER BY due_date, id",
                                PROJECT_ID,
                                false);
    if (!tasks) return std::unexpected(std::move(tasks.error()));

    for (const auto& task : *tasks)
        std::cout << task.id << ": " << task.title << " (" << task.dueDate.value_or("no deadline")
                  << ")\n";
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
    auto result = addTaskAndListOpenTasks(*db);
    if (!result)
    {
        std::println(stderr, "{}", result.error());
        return 1;
    }
}
