# sqlpp

sqlpp is a lightweight, header-only SQLite library for modern C++. Bind ordinary
C++ values, fetch rows into ordinary structs, and handle failures with
`std::expected`.

For a task tracker, fetch unfinished work into a struct that owns its values.
The [usage guide](docs/guide.md) shows the table definition and a complete program.

```cpp
struct Task
{
    std::int64_t id;
    std::string title;
    std::optional<std::string> dueDate;
};

sqlpp::Result<std::vector<Task>> loadOpenTasks(sqlpp::Database& db, std::int64_t projectId)
{
    return db.fetch<Task>(
        "SELECT id, title, due_date AS dueDate FROM tasks "
        "WHERE project_id = ? AND completed = ? ORDER BY due_date, id",
        projectId, false);
}
```

Use `db.execute(sql, values...)` for statements without result columns and
`db.fetch<Row>(sql, values...)` for statements with result columns, including
`INSERT ... RETURNING`. Fetch returns all rows in an owning `std::vector<Row>`.
An empty query succeeds with an empty vector; a failure returns an error instead
of a partial collection.

## Start here

- [Minimal example](docs/examples/minimal.cpp): connect, query, and automatically
  disconnect in one complete program.
- [Usage guide](docs/guide.md): setup, a complete program, binding, mapping, errors,
  transactions, and prepared statements.
- [Custom adapters](docs/adapters.md): bind and decode your own value types.
- API reference: start with `sqlpp::Database`, `sqlpp::Statement`,
  `sqlpp::RowView`, and `sqlpp::sqlite_adapter`.

## Requirements

Copy `sqlpp.hpp` into your project. Consumers need GCC 16+ with a C++26 standard
library supporting reflection, `-std=c++26 -freflection`, SQLite headers, and
SQLite linked with `-lsqlite3`. SQLite is a separate dependency.

Reflection is required for all library use; including `sqlpp.hpp` without it
produces a compile-time error. Clang/clangd 23 cannot analyze the library because
they lack reflection support.

Supported argument and field types are checked at compile time. SQL syntax,
parameter coverage, column names, NULLs, and value ranges are checked at runtime.
There is no compile-time validation of SQL against your database schema.
