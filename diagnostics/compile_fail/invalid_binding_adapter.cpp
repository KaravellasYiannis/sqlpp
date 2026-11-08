// expected-error: unsupported binding type 'Value' for argument 2
// expected-error: sqlite_adapter<T>::bind() must return sqlpp::AdapterResult<void>
#include <sqlpp.hpp>

struct Value
{
};
template <>
struct sqlpp::sqlite_adapter<Value>
{
    static void bind(sqlite3_stmt*, int, const Value&);
};
void
fetch(sqlpp::Database& db)
{
    struct Row
    {
        int id;
    };
    auto rows = db.fetch<Row>(
        "SELECT :id AS id WHERE :value", sqlpp::arg("id", 1), sqlpp::arg("value", Value{}));
}
