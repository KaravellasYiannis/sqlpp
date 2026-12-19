# sqlpp

sqlpp is a lightweight, header-only SQLite library for C++26. Write SQL directly,
bind C++ values, and fetch results into ordinary structs.

## Why sqlpp?

I built sqlpp because I wanted a type-safe C++ interface to SQLite while still
writing SQL myself. I wanted C++ to handle the repetitive parts—binding values,
decoding rows, and closing connections—without building another ORM.

C++26 reflection maps result columns to struct fields by name, with no
registration macros. Supported C++ types are checked at compile time; SQL,
column names, and values are checked at runtime. Errors come back as
`std::expected`.

## Quick example

Requires **GCC 16+ with C++26 reflection** and SQLite.

```cpp
struct User
{
    std::int64_t id;
    std::string name;
    std::optional<std::string> email;
};

sqlpp::Result<std::vector<User>>
findUsersByName(sqlpp::Database& db, std::string_view name, std::int64_t minId)
{
    return db.fetch<User>(
        "SELECT id, name, email FROM users WHERE name = ? AND id >= ?",
        name, minId);
}
```

Use `execute()` for statements without result columns, `fetch<Row>()` or
`fetchOne<Row>()` for queries and `RETURNING`, and `stream<Row>()` to decode one
row at a time. For repeated queries or bulk loops, prepare once with
`prepare<Row>()` (`sqlpp::Query<Row>`) or `prepare()` (`sqlpp::Statement`).
Decoded values own their data; SQL NULL maps to `std::optional`.
See the [runnable SELECT example](docs/examples/minimal.cpp) for opening a
database and handling errors.

## What makes sqlpp different?

With sqlpp, you write SQL and define a struct for the **result of the query**.
C++26 reflection matches the returned column names to struct fields, so you can
reorder the `SELECT` list or alias columns without maintaining a separate mapping.
The same approach works for a single table, a join, or an aggregate query.

Built-in readers reject unexpected `NULL`, incompatible SQLite types, and numeric
overflow. Database and mapping errors are returned as `std::expected<T, sqlpp::Error>`.
The trade-off is a newer toolchain: sqlpp requires C++26 reflection, and SQLite
still checks the SQL at runtime.

## Use the library

Copy `sqlpp.hpp` into your project. There is no library to build. Install SQLite
headers and libraries, then compile with reflection enabled and link SQLite:

```sh
g++ -std=c++26 -freflection -I. docs/examples/quickstart.cpp -lsqlite3 -o quickstart
./quickstart
```

Your compiler and standard library must support C++26 reflection. SQLite is a
separate dependency; GoogleTest is needed only for developing sqlpp.

## Documentation

Generated HTML is included in `docs/html/`, with expanded examples and a
searchable API reference. No Doxygen installation is needed to read it:

```sh
./docs.sh
```

This opens `docs/html/index.html` in your browser on Linux or macOS. You can also
open that file directly. To rebuild the HTML, install Doxygen and run
`./docs.sh generate`.
Start with the [usage guide](docs/guide.md), then [custom adapters](docs/adapters.md)
or the `sqlpp::Database`, `sqlpp::Query`, `sqlpp::Statement`, and `sqlpp::RowView` API reference.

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

The narrow row is `(int64_t, string)` with a 33-byte owned string; the wide row
has 8 columns (`int64_t`, two `string`s, `optional<string>`, `int32_t`,
`double`, `bool`, and `optional<int64_t>`).

Compared to unchecked raw SQLite reads and manual column indexing, `sqlpp`
spends a few tens of nanoseconds per row to provide:

- **Automatic reflection mapping** by exact column name (rejecting missing or
  duplicate columns upfront before stepping).
- **Strict runtime type and NULL safety** on every column (`sqlite3_column_type`
  checks, `std::optional<T>` for nullable columns, and numeric overflow checks
  on narrower integer/floating-point types).
- **Structured `std::expected<T, Error>` diagnostics** with SQL, row/column
  context, and source locations, plus parameter count and result-column
  validation on every execution.
- **Owning values** with no dangling pointers after stepping or resetting.

## Development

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
