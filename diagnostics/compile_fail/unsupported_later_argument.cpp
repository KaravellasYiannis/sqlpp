// expected-error: sqlpp: unsupported binding type 'Unsupported' for argument 2
// expected-error: sqlite_adapter<T>::bind(sqlite3_stmt*, int, value) returning sqlpp::AdapterResult<void>
// unexpected-error: required by the constraints
// unexpected-error: bind_positional_all
#include <sqlpp.hpp>

struct Unsupported
{
};
void
execute(sqlpp::Database& db)
{
    auto result = db.execute("INSERT INTO items VALUES (?, ?)", 1, Unsupported{});
}
