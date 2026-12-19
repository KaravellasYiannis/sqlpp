# sqlpp

sqlpp is a lightweight, header-only SQLite library for C++26. Bind ordinary
C++ values, fetch rows into ordinary structs, and handle failures with
`std::expected`.

It uses reflection to map query columns to struct fields—no registration macros.
You write SQL; sqlpp handles binding, decoding, and connection ownership. It is
not an ORM and does not manage schemas or validate SQL at compile time.

Requires **GCC 16+ with C++26 reflection** and SQLite.

```cpp
struct User
{
    std::int64_t id;
    std::string name;
    std::optional<std::string> email;
};

sqlpp::Result<std::vector<User>> addUser(sqlpp::Database& db, std::string_view name)
{
    return db.fetch<User>(
        "INSERT INTO users (name) VALUES (?) RETURNING id, name, email", name);
}
```

Use `execute()` for statements without result columns, `fetch<Row>()` or
`fetchOne<Row>()` for queries and `RETURNING`, and `stream<Row>()` to decode one
row at a time. For repeated queries or bulk loops, prepare once with
`prepare<Row>()` (`sqlpp::Query<Row>`) or `prepare()` (`sqlpp::Statement`).
Decoded values own their data; SQL NULL maps to `std::optional`.
See the [usage guide](docs/guide.md) for the complete example and error handling.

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
