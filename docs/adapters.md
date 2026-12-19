# Custom value adapters

Specialize `sqlpp::sqlite_adapter<T>` for a single column's value type. Supply
binding, reading, or both; an adapter does not map whole rows. Define the
specialization before calls that use it.

- `static sqlpp::AdapterResult<void> bind(sqlite3_stmt*, int index, value)` receives
  a one-based SQLite parameter index. Its value parameter must accept the
  caller's argument. Copy borrowed input as needed; SQLite's `SQLITE_TRANSIENT`
  option copies text and blob data.
- `static sqlpp::AdapterResult<T> read(sqlite3_stmt*, int column, int storageType)`
  receives a zero-based column index and its SQLite storage class (`SQLITE_INTEGER`,
  `SQLITE_FLOAT`, `SQLITE_TEXT`, `SQLITE_BLOB`, or `SQLITE_NULL`) on the current row.
  Return an owning T, or document and enforce any custom lifetime requirements.

The return types must match exactly. `sqlpp::bindable<T>` and
`sqlpp::readable<T>` expose whether these operations are available.
`std::optional<T>` composes with the supported operations and handles NULL.
Row decoding rejects NULL for non-optional fields before invoking their adapter.

## Example: an enum

This adapter stores `Priority` as INTEGER and rejects unknown values when binding
and reading. The example round-trips the enum through a single query; no tables,
files, or other examples are needed.

```sh
g++ -std=c++26 -freflection -I. docs/examples/adapters.cpp -lsqlite3 -o adapters
./adapters
```

\include adapters.cpp

Output: `Priority: 2`.

A specialization can deliberately choose different storage conversions from the
built-ins. Check SQLite storage classes before using its coercing column APIs
if you want strict typing. An adapter receives raw SQLite handles and is
responsible for using them correctly.

Use `sqlpp::AdapterError::conversionFailure(message)` for validation errors and
`sqlpp::AdapterError::sqliteFailure(code)` for native SQLite failures.
`sqlpp::sqliteResult(code)` converts `SQLITE_OK` to successful
`AdapterResult<void>` and other codes to SQLite adapter errors. The library adds
SQL, call-site, and column/parameter context when propagating adapter errors to
public `sqlpp::Error` results.
