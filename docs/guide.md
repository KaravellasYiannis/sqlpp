# Usage guide

## Connect, query, disconnect

This complete program opens `app.sqlite`, runs a query with a bound
value, and prints the decoded result. It needs no tables or setup:

\include minimal.cpp

```sh
g++ -std=c++26 -freflection -I. docs/examples/minimal.cpp -lsqlite3 -o minimal
./minimal
```

Output:

```text
Hello, sqlpp!
```

`Database` closes its connection automatically when destroyed; no explicit
disconnect call is needed. `app.sqlite` is created in the current directory if
it does not exist; replace it with your application's database path. `fetch`
returns owning values and destroys its internal statement before returning.

## A task tracker

This command-line program opens `tasks.sqlite`, creates a task table if needed,
adds a task, and lists unfinished work for a project. The database persists
between runs. Each run adds another task; in an application, the project, title,
and optional deadline would come from user input.

Dates are stored as ISO `YYYY-MM-DD` text, so they sort chronologically. A missing
deadline is SQL NULL and decodes as a disengaged `std::optional<std::string>`.

\include quickstart.cpp

Compile the example with `sqlpp.hpp` on your include path and link SQLite:

```sh
g++ -std=c++26 -freflection -I. docs/examples/quickstart.cpp -lsqlite3 -o task-tracker
./task-tracker tasks.sqlite
```

The first run prints:

```text
1: Review the website accessibility audit (no deadline)
```

## Affected-row counts

`execute()` returns `Result<std::int64_t>`. Check for an error before reading
the count:

```cpp
auto inserted = db.execute(
    "INSERT INTO items (id) VALUES (?) ON CONFLICT DO NOTHING", 1);
if (!inserted) return std::unexpected(std::move(inserted.error()));
// *inserted is 1 when inserted, 0 when skipped.
```

The value follows SQLite's `sqlite3_changes64()` semantics: it counts direct
INSERT, UPDATE, and DELETE rows. UPDATE counts matching rows even when their
values are unchanged. Trigger changes, cascading foreign-key actions, and
implicit REPLACE deletions are excluded.

For other statements (including DDL, PRAGMAs, and transaction commands), ignore
the value: SQLite retains the previous DML count, which may not be zero. Do not
use the same connection concurrently while executing and reading its count.
SQL with result columns still requires `fetch<Row>()`, including DML with RETURNING.

## Binding values

Pass positional values after the SQL string. Values go through SQLite's binding
API, separately from SQL text; do not concatenate user input into SQL. Bind values
cannot stand in for SQL identifiers such as table or column names.

| C++ value | SQLite representation |
| --- | --- |
| Integral types up to 64 bits, including `bool` | INTEGER; unsigned values must fit signed 64 bits |
| Floating-point types | REAL; finite values must fit `double` |
| `std::string`, `std::string_view`, character arrays/literals | TEXT, copied by SQLite |
| `sqlpp::Blob` (`std::vector<std::byte>`) | BLOB, copied by SQLite |
| `nullptr`, `std::nullopt`, disengaged `std::optional<T>` | NULL |
| Engaged `std::optional<T>` | The contained value's representation |
| Custom type | Its `sqlpp::sqlite_adapter<T>` specialization |

Raw `char*` and `const char*` arguments are intentionally unsupported. Wrap them
in `std::string_view` or `std::string`. Use ordinary `?` placeholders for positional
binding; sparse numbered placeholders such as `?5` use SQLite's index-based count.
Every call to execute, fetch, or query validates parameter coverage.

Named binding helps make queries with several filters easier to read. This
function lists a project's unfinished tasks due before a caller-supplied ISO date:

```cpp
sqlpp::Result<std::vector<Task>> tasks_due_before(
    sqlpp::Database& db, std::int64_t project_id, std::string_view deadline)
{
    return db.fetch<Task>(
        "SELECT id, title, due_date FROM tasks "
        "WHERE project_id = :project_id AND completed = :completed "
        "AND due_date < :deadline ORDER BY due_date, id",
        sqlpp::arg("project_id", project_id),
        sqlpp::arg("completed", false),
        sqlpp::arg("deadline", deadline));
}
```

Names may include `:`, `@`, or `$`; use the full prefixed name to disambiguate SQL
that uses different prefixes for the same text. Do not mix positional and named
arguments. Missing, unknown, or duplicate supplied names are errors. Repeated
occurrences of the same SQLite named parameter share one binding.
`sqlpp::arg()` borrows both its name and value: pass it in the same full expression
or ensure both outlive its use. `SQLPP_ARG(name)` is shorthand for `arg("name", name)`.

## Mapping rows

Declare a default-constructible public aggregate with at least one directly
declared field and no base classes. Fields must be writable, readable through an
adapter, and cannot be references or bit-fields. Reflection discovers fields;
there are no registration macros and no recursive nested-record mapping.

Every field must match exactly one column name, case-sensitively. Use SQL aliases
when database names differ from your C++ fields. Column order does not matter.
Extra columns are ignored. Missing fields and duplicate matching names fail even
for an empty result; default member initializers do not replace missing columns.
Mapping is validated before stepping, including for write statements with RETURNING.

| Result field | Accepted SQLite storage |
| --- | --- |
| Integral type | INTEGER within the field's range |
| `bool` | INTEGER; any nonzero 64-bit integer is true |
| Floating-point type | INTEGER or REAL within range; ordinary rounding is allowed |
| `std::string` | TEXT, copied into an owning string |
| `sqlpp::Blob` | BLOB, copied into an owning byte vector |
| `std::optional<T>` | NULL or a value accepted by T's reader |

Non-optional NULLs fail. Built-in readers reject text/numeric/blob coercions.
`std::string_view` has no built-in reader because result values should own their
storage. Custom adapters control the lifetimes and conversions of their values.

## Handling errors and transactions

`sqlpp::Result<T>` is `std::expected<T, sqlpp::Error>`. Check the result before
accessing its value. Print errors to standard error with
`std::println(stderr, "{}", result.error())` (include `<cstdio>` and `<print>`).
Stream output with `operator<<` is also supported.
These include available SQL, source location, operation, row, field, column,
parameter, and type information. `std::format("{}", result.error())` and
`result.error().toString()` return that diagnostic text as a string.
`sqlpp::format_error(error)` remains supported for existing callers. `Error::kind` lets
you branch on structured errors without parsing messages; `sqlite_code` is
populated for native SQLite failures. Standard-library allocation failures can
still throw.

`Error::message` contains only the short explanation; use `toString()` for the
complete diagnostic.

A fetch failure discards the partial vector. It does not roll back side effects
from stepping SQL, including `INSERT ... RETURNING`. Use an explicit transaction
when you need that guarantee. This function assumes the connection is not already
in a transaction; it propagates failures and reports rollback errors as well:

```cpp
// Create both initial tasks together, or leave the project unchanged.
sqlpp::Result<void> add_launch_checklist(sqlpp::Database& db, std::int64_t project_id)
{
    auto begun = db.execute("BEGIN");
    if (!begun) return std::unexpected(std::move(begun.error()));

    auto rollback = [&](sqlpp::Error error) -> sqlpp::Result<void>
    {
        auto rolled_back = db.execute("ROLLBACK");
        if (!rolled_back)
            error.message += "\nRollback also failed: " + rolled_back.error().toString();
        return std::unexpected(std::move(error));
    };

    auto review = db.execute(
        "INSERT INTO tasks (project_id, title) VALUES (?, ?)",
        project_id, "Review the accessibility audit");
    if (!review) return rollback(std::move(review.error()));

    auto publish = db.execute(
        "INSERT INTO tasks (project_id, title) VALUES (?, ?)",
        project_id, "Publish the website");
    if (!publish) return rollback(std::move(publish.error()));

    auto committed = db.execute("COMMIT");
    if (!committed) return rollback(std::move(committed.error()));
    return {};
}
```

Only one executable SQL statement is accepted per call. Issue schema changes and
transaction commands separately. The library has no transaction guard API.

## Prepared statements and borrowed rows

Prefer execute and fetch for ordinary operations. `Database::prepare()` returns
an unbound owning statement. `Database::query()` prepares and binds, but does not
step. For example, an overdue-task report can process rows one at a time without
keeping the full result in memory. This program uses the quickstart's `tasks`
table and accepts the same optional database path. Tasks without a deadline are
excluded by the SQL comparison.

Low-level callers explicitly handle step errors and current rows:

\include statements.cpp

`Statement::step()` returns `true` for a row and `false` when finished.
`RowView::get<T>()` uses zero-based column indices; parameter binding uses
one-based indices. A row view is borrowed and must not be used after stepping,
resetting, moving, assigning, or destroying its statement. Built-in decoded
strings and blobs own their values and survive these changes.

`reset()` rewinds execution and preserves bindings; `clear_bindings()` replaces
bindings with NULL. Manual `Statement::bind()` calls do not enforce complete
parameter coverage: the low-level caller controls binding and reuse. A statement
can outlive its Database wrapper: SQLite defers closing the connection until its
statements are finalized. Native handles are borrowed; do not close or finalize
them yourself.
