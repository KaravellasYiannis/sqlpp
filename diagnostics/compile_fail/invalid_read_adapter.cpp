// expected-error: unsupported result type for field 'id' in 'Row': 'Value'
// expected-error: sqlite_adapter<T>::read() must return sqlpp::AdapterResult<T>
// unexpected-error: required by the constraints
#include <sqlpp.hpp>

struct Value
{
};
template <>
struct sqlpp::sqlite_adapter<Value>
{
    static Value read(sqlite3_stmt*, int, int);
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
