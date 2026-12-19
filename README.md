<h1 align="center">sqlpp</h1>

sqlpp is a type-safe, header-only C++26 wrapper for SQLite with a small,
straightforward API. Write SQL directly, pass C++ values as parameters, and
fetch rows into plain structs. C++26 reflection maps columns to fields without
registration macros.

<p align="center">
  <a href="#quickstart">Quickstart</a> ·
  <a href="#basic-apis">Basic APIs</a> ·
  <a href="docs/guide.md">Usage guide</a> ·
  <a href="#benchmarks">Benchmarks</a>
</p>

## Why sqlpp?

I built sqlpp because I wanted a lightweight, type-safe C++ interface to SQLite
that still let me write raw SQL. I wanted C++ to handle the repetitive
parts—binding values, decoding rows, and closing connections—without building
another ORM. The entire wrapper fits in a single header, [sqlpp.hpp](sqlpp.hpp) at ~1,859 lines of code.

C++26 reflection maps result columns to struct fields by name, with **no**
registration macros. Supported C++ types are checked at compile time; SQL,
column names, and values are checked at runtime. Errors come back as
`std::expected`.

## Quickstart

**Requirements:** GCC 16+ with C++26 reflection, and SQLite development headers
and libraries.

Copy [sqlpp.hpp](sqlpp.hpp) into your project. There is no separate sqlpp library
to build. To compile and run the [quickstart example](docs/examples/quickstart.cpp)
from the repository root:

```sh
g++ -std=c++26 -freflection -I. docs/examples/quickstart.cpp -lsqlite3 -o quickstart
./quickstart
```

## Basic APIs

### `fetch<Row>()`: collect all matching rows

Use `fetch<Row>()` when you want the whole result as a `std::vector<Row>`.
Pass values in `?` order; returned column names must match the struct fields.
A SQL `NULL` becomes `std::nullopt` in an optional field.

```cpp
struct User
{
    std::int64_t id;
    std::string name;
    std::optional<std::string> email;
};

sqlpp::Result<std::vector<User>>
findUsersByName(sqlpp::Database& db, std::string_view name, std::int64_t age)
{
    return db.fetch<User>(
        "SELECT id, name, email FROM users WHERE name = ? AND age >= ?",
        name, age);
}
```

### `execute()`: run a statement without result columns

Use `execute()` for writes without `RETURNING` or for schema changes. For an
`INSERT`, `UPDATE`, or `DELETE`, it returns the number of rows directly changed.

```cpp
auto inserted = db.execute("INSERT INTO users (name, age) VALUES (?, ?)", "Ada", 36);
if (!inserted) return std::unexpected(std::move(inserted.error()));
std::println("Inserted {} row(s)", *inserted);
```

### `fetchOne<Row>()`: look up at most one row

Use `fetchOne<Row>()` for a lookup by primary key or another unique value.
Zero rows gives you `std::nullopt`; more than one row is an error.

```cpp
auto user = db.fetchOne<User>("SELECT id, name, email FROM users WHERE id = ?", 1);
if (!user) return std::unexpected(std::move(user.error()));
if (*user) std::println("{}", (*user)->name);
```

### `stream<Row>()`: process rows one at a time

Use `stream<Row>()` when you don't need to collect the whole result. Check for
errors both when opening the stream and as you read each row.

```cpp
auto users = db.stream<User>("SELECT id, name, email FROM users WHERE age >= ?", 18);
if (!users) return std::unexpected(std::move(users.error()));

for (auto&& user : *users)
{
    if (!user) return std::unexpected(std::move(user.error()));
    std::println("{}", user->name);
}
```

### `prepare<Row>()`: reuse a typed query

Use `prepare<Row>()` to run the same query with different values. The returned
`sqlpp::Query<Row>` maps columns once and supports `fetch()` and `fetchOne()`.

```cpp
auto byId = db.prepare<User>("SELECT id, name, email FROM users WHERE id = ?");
if (!byId) return std::unexpected(std::move(byId.error()));

for (auto id : {1, 2})
{
    auto user = byId->fetchOne(id);
    if (!user) return std::unexpected(std::move(user.error()));
    if (*user) std::println("{}", (*user)->name);
}
```

### `prepare()`: reuse a statement for writes

Use `prepare()` to avoid preparing the same SQL on every iteration of a write
loop. Call `execute()` on the returned `sqlpp::Statement` with new values each time.

```cpp
auto updateAge = db.prepare("UPDATE users SET age = age + ? WHERE id = ?");
if (!updateAge) return std::unexpected(std::move(updateAge.error()));

for (auto id : {1, 2})
{
    auto changed = updateAge->execute(1, id);
    if (!changed) return std::unexpected(std::move(changed.error()));
}
```

See the [runnable SELECT example](docs/examples/minimal.cpp) for opening a
database and printing errors. For more detail, see the [usage guide](docs/guide.md).

## What makes sqlpp different?

With sqlpp, you write SQL and define a struct for the **result of the query**.
C++26 reflection matches the returned column names to struct fields, so you can
reorder the `SELECT` list or alias columns without maintaining a separate mapping.
The same approach works for a single table, a join, or an aggregate query.

Built-in readers reject unexpected `NULL`, incompatible SQLite types, and numeric
overflow. Database and mapping errors are returned as `std::expected<T, sqlpp::Error>`.
The trade-off is a newer toolchain: sqlpp requires C++26 reflection, and SQLite
still checks the SQL at runtime.

## Documentation

- [Usage guide](docs/guide.md): binding values, mapping rows, handling errors,
  and managing transactions.
- [Custom adapters](docs/adapters.md): binding and reading your own types.
- [Runnable examples](docs/examples/): from a minimal query to prepared
  statements and transactions.

The checkout includes a searchable HTML API reference. Run `./docs.sh` to
open it on Linux or macOS, or open `docs/html/index.html` directly. To rebuild
it, install Doxygen and run `./docs.sh generate`.

## Benchmarks

In-memory comparison on SQLite 3.54.1 (`SQLITE_OPEN_NOMUTEX`, `-O2 -DNDEBUG`,
isolated process per library, median of 5 runs after 1 warmup). All three paths
link the same system SQLite library; fixture setup, statement preparation for
reused queries/inserts, verification, and cleanup are outside the timings.

| Scenario | sqlpp | [SQLiteCpp](https://github.com/SRombauts/SQLiteCpp) | Raw SQLite |
|---|---:|---:|---:|
| Fetch one, prepared (100,000 lookups) | 28.36 ms (283.6 ns/row) | 28.82 ms (288.2 ns/row) | 26.47 ms (264.7 ns/row) |
| Fetch into vector (1,000,000 narrow rows, 2 cols) | 108.91 ms (108.9 ns/row) | 114.50 ms (114.5 ns/row) | 91.09 ms (91.1 ns/row) |
| Iterate rows (1,000,000 narrow rows, 2 cols) | 72.27 ms (72.3 ns/row) | 75.14 ms (75.1 ns/row) | 55.05 ms (55.0 ns/row) |
| Fetch wide into vector (200,000 rows, 8 cols) | 66.88 ms (334.4 ns/row) | 69.70 ms (348.5 ns/row) | 55.23 ms (276.1 ns/row) |
| Iterate wide rows (200,000 rows, 8 cols) | 47.40 ms (237.0 ns/row) | 52.46 ms (262.3 ns/row) | 37.98 ms (189.9 ns/row) |
| Batch inserts (100,000 rows, 1 tx) | 21.13 ms (211.3 ns/row) | 20.13 ms (201.3 ns/row) | 20.51 ms (205.1 ns/row) |

In these read workloads, sqlpp took about **17–58 ns more per row** than raw
SQLite. That's because the raw path reads columns by index and sqlpp maps by name and validates
values as it decodes them into owning C++ types.

## Development

Feel free to [open an issue](https://github.com/KaravellasYiannis/sqlpp/issues)
to report a bug or suggest an improvement, or
[submit a pull request](https://github.com/KaravellasYiannis/sqlpp/pulls).

With GoogleTest installed, run `./test.sh` (debug) or `./test.sh release`.

Enable the optional documentation hook once per clone:

```sh
git config core.hooksPath .githooks
```

The post-commit hook regenerates HTML when Doxygen is available and warns
otherwise. Generated changes are left unstaged for the next commit; the hook
never creates or amends commits. To include fresh HTML in the current commit,
run `./docs.sh generate` before staging. If you already use a custom hooks path,
integrate `.githooks/post-commit` there instead of replacing your configuration.
