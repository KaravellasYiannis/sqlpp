# sqlpp development guide

sqlpp is a lightweight, header-only SQLite library for C++26. Favor developer
experience, type safety, small abstractions, and standard-library types.

## Repository

- Edit `sqlpp.hpp` directly; it is the source and distributed header.
- Consumers need GCC 16+ with `-std=c++26 -freflection` and SQLite (`-lsqlite3`).
  SQLite is not bundled; GoogleTest is only a development dependency.
- Follow `.clang-format` and preserve section markers:
- Keep tests scoped, do not add unnecessary tests

  ```cpp
  ////////////////////////////////
  //~ yk: Section title
  ```

- Keep usage documentation in `docs/guide.md`, adapter documentation in
  `docs/adapters.md`, and runnable examples in `docs/examples/`.
- Avoid new tooling or abstractions without a concrete benefit. You must first confront the user

## API contracts

- `execute(sql, values...)` returns `Result<std::int64_t>` for statements without
  result columns: SQLite's direct DML changes count; ignore it for non-DML SQL.
  `fetch<Row>(sql, values...)` returns `Result<std::vector<Row>>` for
  statements with result columns, including `INSERT ... RETURNING`.
- Fetch is eager: values own their data, empty results succeed, and failures
  return no partial collection. Keep stepping and borrowed views in the low-level
  `Statement`/`RowView` API.
- `Result<T>` is `std::expected<T, Error>`. Preserve structured runtime errors
  and focused compile-time diagnostics. Errors support stream insertion and
  standard formatting; prefer `std::println(stderr, "{}", error)` in examples.
- Bind values through SQLite's binding API. Check supported types and adapter
  contracts at compile time; SQL, parameter coverage, NULLs, and value ranges at
  runtime. Duplicate named arguments must not conceal unbound parameters.
- Reflection maps default-constructible public aggregates with directly declared,
  writable fields and no bases, references, or bit-fields. Match exact column
  names before stepping, even for empty results. Missing or duplicate matching
  columns fail; extra columns are ignored.
- `std::optional<T>` represents NULL. Built-in readers reject unexpected NULLs,
  incompatible SQLite types, and numeric overflow. Custom column conversions
  belong in `sqlite_adapter<T>`; adapters own their lifetime guarantees.
- Mapping failures must not execute SQL. Failures after stepping do not imply
  rollback; callers use explicit transactions. SQL is not schema-checked at
  compile time.

## Validation

```sh
./test.sh                         # Debug
./test.sh release                 # Release
./test.sh -- --gtest_filter='DatabaseTest.*'
```

The runner uses `CXX` (default `g++`), enables reflection, and runs runtime tests
plus intentional compiler failures and source-location checks. Keep runtime
coverage in `tests/`, compile failures in `diagnostics/compile_fail/`, and preserve
multiple-translation-unit coverage. Examples in `diagnostics/runtime/` and
`docs/examples/` need separate validation when changed.
