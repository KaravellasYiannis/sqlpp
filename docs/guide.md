# Usage guide

## Setup and first query

Copy `sqlpp.hpp` into your project. Use GCC 16+ with a standard library supporting
C++26 reflection, and install SQLite headers and libraries:

```sh
g++ -std=c++26 -freflection -I. docs/examples/quickstart.cpp -lsqlite3 -o quickstart
./quickstart
```

This complete example creates an in-memory database, binds named values, and
decodes `INSERT ... RETURNING` into an ordinary struct:

\include quickstart.cpp

Output:

```text
1: Ada (no email)
```

`Database` closes automatically. Use a file path instead of `":memory:"` to open
or create a persistent database. Pass `sqlpp::OpenOptions` to control read-only
access, file creation, or SQLite threading mode: connections default to
`SQLITE_OPEN_NOMUTEX` (separate connections per thread are safe; do not use the
same connection concurrently without external synchronization). Set
`{.serialized = true}` for `SQLITE_OPEN_FULLMUTEX`. For a query without any
table setup, see `docs/examples/minimal.cpp`.

Reflection is required even when you do not map structs. Clang/clangd 23 cannot
analyze the library because they lack reflection support.

## Execute and fetch

- `execute(sql, values...)` runs SQL **without result columns**. It returns
  `Result<std::int64_t>`: the direct INSERT, UPDATE, or DELETE row count.
  Ignore the count for other statements.
- `fetch<Row>(sql, values...)` runs SQL **with result columns**, including
  `INSERT ... RETURNING`. It returns `Result<std::vector<Row>>`.
- `fetchOne<Row>(sql, values...)` returns `Result<std::optional<Row>>`: `std::nullopt`
  for zero rows, the row for one row, or `ErrorKind::multipleRows` if more than one row
  is produced.
- For repeated queries or bulk loops, `db.prepare(sql)` returns a reusable `Statement`
  with `stmt->execute(values...)`, and `db.prepare<Row>(sql)` returns a reusable
  `Query<Row>` (mapping columns once upfront) with `query->fetch(values...)` and
  `query->fetchOne(values...)`.

Fetch is eager: built-in decoded values own their data, an empty result succeeds,
and an error returns no partial collection. Each call accepts one SQL statement.

```cpp
auto changed = db.execute("UPDATE users SET email = ? WHERE id = ?", "ada@example.org", 1);
if (!changed) return std::unexpected(std::move(changed.error()));
std::println("Updated {} users", *changed);

auto byId = db.prepare<User>("SELECT id, name, email FROM users WHERE id = ?");
if (!byId) return std::unexpected(std::move(byId.error()));
auto user = byId->fetchOne(1);
if (!user) return std::unexpected(std::move(user.error()));
```

See `sqlpp::Database::execute()` for SQLite's affected-row counting rules.

## Stream typed rows

Use `stream<Row>()` to process rows one at a time with the same field mapping as
`fetch<Row>()`. The outer result reports prepare, binding, and mapping errors.
The loop sees step or decoding errors as an item, then the range ends.

```cpp
auto users = db.stream<User>(
    "SELECT id, name, email FROM users WHERE id > ?", 10);
if (!users) return std::unexpected(std::move(users.error()));

for (auto&& user : *users) {
    if (!user) return std::unexpected(std::move(user.error()));
    std::println("{}", user->name);
}
```

The range owns the statement and is single-pass. Keep the database open and
avoid schema changes while using the range. Move a row out if you need it after
advancing. You can stop with `break`; destroy the range to release the
unfinished statement. For writes with
`RETURNING`, stopping early or hitting an iteration error does not roll back the
write. Use an explicit transaction when rollback is needed.

## Binding values

Pass values after the SQL string, using `?` placeholders. Values go through
SQLite's binding API; never concatenate user input into SQL. Parameters represent
values, not table or column names.

| C++ value | SQLite representation |
| --- | --- |
| Integral types up to 64 bits, including `bool` | INTEGER; unsigned values must fit signed 64 bits |
| Floating-point types | REAL; finite values must fit `double` |
| `std::string`, `std::string_view`, character arrays/literals | TEXT, copied by SQLite |
| `sqlpp::Blob` (`std::vector<std::byte>`) | BLOB, copied by SQLite |
| `nullptr`, `std::nullopt`, disengaged `std::optional<T>` | NULL |
| Engaged `std::optional<T>` | The contained value's representation |
| Custom type | Its `sqlpp::sqlite_adapter<T>` specialization |

Wrap raw `char*` and `const char*` in `std::string_view` or `std::string`.
For named parameters, pass `sqlpp::arg()` values instead:

```cpp
auto users = db.fetch<User>(
    "SELECT id, name, email FROM users WHERE name = :name",
    sqlpp::arg("name", "Ada"));
```

Do not mix positional and named arguments. Every execute, fetch, fetchOne, stream, or query call
checks parameter coverage; missing, unknown, or duplicate supplied names fail.
Repeated occurrences of the same named parameter share one binding.
`arg()` borrows its name and value: pass it directly in the call, as above.
`SQLPP_ARG(name)` is shorthand for `arg("name", name)`.

## Mapping rows and NULL

Use a default-constructible public aggregate with at least one directly declared,
writable field and no bases, references, or bit-fields. There are no registration
macros or recursive nested-record mappings.

Fields match column names **exactly and case-sensitively**, regardless of order.
Use SQL aliases when names differ. Extra columns are ignored; missing or duplicate
matching columns fail, even for empty results. Default member initializers do not
replace missing columns. Mapping is checked before executing the statement.

| Result field | Accepted SQLite storage |
| --- | --- |
| Integral type | INTEGER within the field's range |
| `bool` | INTEGER; any nonzero 64-bit integer is true |
| Floating-point type | INTEGER or REAL within range; ordinary rounding is allowed |
| `std::string` | TEXT, copied into an owning string |
| `sqlpp::Blob` | BLOB, copied into an owning byte vector |
| `std::optional<T>` | NULL or a value accepted by T's reader |

Use `std::optional<T>` for nullable columns. Other fields reject NULL.
Built-in readers reject text/numeric/blob coercions and do not read into
`std::string_view`. [Custom adapters](adapters.md) control their own conversions
and lifetime guarantees.

Supported C++ types and adapter contracts are checked at compile time. SQL,
parameter coverage, column names, NULLs, and value ranges are checked at runtime.
SQL is not checked against your database schema at compile time.

## Errors and transactions

`sqlpp::Result<T>` is `std::expected<T, sqlpp::Error>`. Check before accessing the
value; propagate with `std::unexpected(std::move(result.error()))` or print:

```cpp
std::println(stderr, "{}", result.error()); // Include <cstdio> and <print>.
```

Formatted errors include SQL, source location, and available row, field, column,
and parameter context. Use `Error::kind` and `Error::sqliteCode` to inspect
structured errors rather than parsing messages. `Error::message` is only the
short explanation; see `sqlpp::Error` for formatting options. Standard-library
allocation failures can still throw.

**A failed fetch does not roll back writes**, including `INSERT ... RETURNING`.
Use explicit `BEGIN`, `COMMIT`, and `ROLLBACK` statements when changes must succeed
together. There is no transaction guard API.

This helper rolls back if either insert or the commit fails, preserving rollback
errors too. It assumes the connection is not already in a transaction.

\snippet transactions.cpp transaction

The complete runnable example in `docs/examples/transactions.cpp` deliberately fails a
duplicate insert, checks that no rows remain, then checks a successful commit.
Build it with the same flags as the quickstart.

## Prepared statements and borrowed rows

For manual row-by-row processing, `Database::query()` prepares and binds without
stepping. `Database::prepare()` returns a persistent, unbound `Statement` that
can be stepped manually or reused for commands via `Statement::execute()`.

\include statements.cpp

`Statement::step()` returns `true` for a row and `false` when finished, or an error.
`RowView::get<T>()` uses zero-based column indices; binding uses one-based indices.
Row views are borrowed: do not use them after stepping, resetting, moving,
assigning, or destroying their statement. Built-in decoded strings and blobs own
their values.

For reuse, `reset()` preserves bindings and `clearBindings()` replaces them with
NULL. Manual `Statement::bind()` does not enforce complete parameter coverage.
See `sqlpp::Statement` and `sqlpp::RowView` for ownership and native-handle details.
