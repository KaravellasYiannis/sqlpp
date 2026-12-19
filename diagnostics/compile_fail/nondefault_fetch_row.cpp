// expected-error: sqlpp: fetched structs must be default constructible
#include <sqlpp.hpp>

struct Value
{
    Value() = delete;
    explicit Value(int);
};
template <>
struct sqlpp::sqlite_adapter<Value>
{
    static sqlpp::AdapterResult<Value> read(sqlite3_stmt*, int, int);
};
struct Row
{
    Value id;
};
void
fetch(sqlpp::Database& db)
{
    auto rows = db.fetch<Row>("SELECT 1 AS id");
}
