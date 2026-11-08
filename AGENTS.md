# sqlpp: product direction and development guide

## Goal

sqlpp is a lightweight, header-only, modern C++ library for interacting with
SQLite. Its main selling points are developer experience and type safety.
SQLx in Rust is an inspiration for the experience, rather than a feature list
to reproduce.

Use modern C++ features when they simplify usage, ownership, or diagnostics.
Prefer small, concrete abstractions and standard-library types. Keep the
implementation understandable; simplicity includes both the caller's code
and the library's internals.

The distribution is one self-contained `sqlpp.hpp`. Consumers provide a C++26
compiler and standard library with reflection, SQLite headers, and a SQLite library to link.
SQLite is a separate dependency; its implementation is not bundled.
The supported automatic-mapping toolchain is currently GCC 16+ with
`-std=c++26 -freflection`. Installed Clang/clangd 23 lacks reflection support;
the header rejects inclusion without reflection, so clangd cannot analyze the library.


## Agreed primary API

There are two categories of operations:

```cpp
db.execute(sql, values...);    // sqlpp::Result<void>
db.fetch<Row>(sql, values...); // sqlpp::Result<std::vector<Row>>
```

`Result<T>` means `std::expected<T, sqlpp::Error>`.

### Commands

`execute` runs an operation that produces no result rows, such as an ordinary
INSERT, UPDATE, DELETE, or schema change. It returns success or a structured
error. The agreed return type is `Result<void>`.

### Queries

`fetch<T>` runs an operation that produces rows and decodes each row into `T`.
It reads and decodes all results before returning an owning collection.

The following illustrates the target API. Assume `db` is an open database:

```cpp
struct User
{
    std::int64_t id;
    std::string name;
};

std::string username = "John";
auto result = db.fetch<User>(
    "SELECT id, name FROM users WHERE active = ? AND name = ?",
    true, username);

if (!result)
{
    std::cerr << sqlpp::format_error(result.error()) << '\n';
    return;
}

for (const auto& user : *result)
{
    // user is a fully decoded User with owning field values.
}
```

- An empty result is a successful empty vector.
- Any preparation, binding, execution, or decoding failure returns an error.
- A failure on a later row does not return a partially successful collection.
- Successful values remain usable after the internal statement is destroyed.
- Normal callers do not call `step()` or manage a current-row view.
- A standard vector supplies iteration; a custom range is unnecessary for this
  eager API.

The distinction is whether SQL produces rows, rather than its leading verb.
For example, INSERT with RETURNING belongs in `fetch`.

Lazy streaming is a separate possible future API. It would need an explicit
way to report errors encountered during iteration. Do not change the eager
contract of `fetch` to introduce streaming implicitly.

## Parameter binding

Both primary operations accept bound values after the SQL argument. Positional
arguments bind to `?` placeholders in order, as in the example above. Values
are passed through SQLite's binding API, separately from SQL text.

- Supported C++ argument types are checked at compile time.
- Unsupported types produce a focused diagnostic explaining the supported
  alternatives or the adapter customization point.
- Parameter coverage and value representability are checked at runtime.
- `std::optional<T>` represents a nullable value; a disengaged optional binds
  SQL NULL. `std::nullopt` is also supported.
- Custom value types use `sqlpp::sqlite_adapter<T>`. An adapter may support
  binding, reading, or both.

Positional binding is the primary interface. The existing explicit named
binding facility is an additional capability. Matching argument counts alone
is insufficient: duplicate supplied names must not conceal unbound parameters.

## Type safety and row mapping

Separate guarantees that the compiler can establish from checks requiring the
SQL statement and actual database values:

- Compile time: supported C++ binding/result types and valid customization
  contracts.
- Runtime: SQL validity, parameter coverage, column compatibility, unexpected
  NULLs, and conversion range errors.

The user-facing row type is an ordinary, default-constructible public aggregate
struct with at least one directly declared field and no base classes. C++26
reflection discovers fields; users do not register them or write mapping macros.
Fields must be writable, readable through a value adapter, and cannot be
references or bit-fields. Nested records need an adapter for the individual
column; there is no recursive object mapping.

Mapping uses exact, case-sensitive column names, including SQL aliases. Each
field must have exactly one matching column. Missing fields and duplicate
matching names are errors, even for an empty result. Extra columns are ignored.
Default member initializers do not substitute for missing columns. Mapping is
validated before stepping, so mapping failures do not execute a write statement.
Decoding or execution errors after stepping do not promise to undo side effects;
use an explicit transaction when rollback is needed.

Value adapters convert individual columns; reflection handles whole-row mapping.
Custom adapters are responsible for the lifetime of values they return.

Nullable fields use `std::optional<T>`. Non-optional NULLs are errors.
Built-in integers and booleans require SQLite INTEGER; floating-point types
accept INTEGER or REAL; strings require TEXT and blobs require BLOB. Built-in
readers reject automatic text/numeric/blob coercions. Numeric range overflow
is an error. Booleans interpret any nonzero 64-bit integer as true. Ordinary
floating-point rounding is allowed; exact precision preservation is not promised.
Custom adapters can deliberately implement different conversion semantics.

Compile-time checking of SQL against a database schema is not an implemented
or agreed baseline guarantee. SQLx-style schema checking would require its
own design for supplying schema information to the compiler.

## Errors and ownership

Keep `std::expected` and structured errors as the normal failure interface.
Errors should explain the failed operation and relevant SQL, call site,
parameter, or column. Preserve focused compile-time diagnostics as part of
the developer experience.

This does not currently promise that standard-library allocation failures
cannot throw exceptions.

Small owning `Database` and `Statement` classes are appropriate. They manage
SQLite handles through RAII and move semantics. Low-level prepared statements
and borrowed row views may remain available for explicit control, but their
state and lifetime rules must be clear. The primary eager API should spare
ordinary callers from those details.

## Current implementation versus target

The repository has connection/statement ownership, `execute`, reflected eager
`fetch<T>`, `prepare`, a low-level `query` convenience method, binding adapters,
typed `RowView::get<T>`, structured errors, and diagnostic tests.

The low-level `query` prepares and binds a statement; callers must step it.
`fetch<T>` owns that process and returns decoded values. Keep the primary eager
API simple rather than adding overlapping fetch variants without a concrete need.

## Development workflow

- Edit the root `sqlpp.hpp` directly. It is both the authoritative source and
  the distributed header; there is no generation step or separate library
  compilation.
- Keep section markers in this form:

  ```cpp
  ////////////////////////////////
  //~ yk: Section title
  ```

- Follow `.clang-format`; `.clangd` configures editor parsing.
- Keep runtime tests in `tests/` and intentional compilation failures in
  `diagnostics/compile_fail/`.
- Preserve testing across multiple translation units, since users may include
  the header from multiple source files.
- GoogleTest is a development dependency, not a consumer dependency.
- Avoid adding build tooling, frameworks, or abstractions without a concrete
  benefit to this small library.

Run the suite with:

```sh
./test.sh                         # Debug: -O0 -g
./test.sh release                 # Release: -O2 -g -DNDEBUG
./test.sh -- --gtest_filter='DatabaseTest.*'
CXX=g++ ./test.sh
```

The runner compiles and runs runtime tests, then checks intentional compiler
errors and their source locations. Every invocation runs checks; there is no
separate build-only mode. The standalone example under `diagnostics/runtime/`
is not automatically executed by the runner. The runner checks reflection
support and supplies `-freflection` in both debug and release modes.
