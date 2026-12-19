// expected-error: sqlpp: unsupported result type: 'Value'
// expected-error: sqlite_adapter<T>::read() must return sqlpp::AdapterResult<T>
// unexpected-error: could not convert
// unexpected-error: required by the constraints
#include <sqlpp.hpp>

struct Value
{
    Value() = delete;
};
template <>
struct sqlpp::sqlite_adapter<Value>
{
    static Value read(sqlite3_stmt*, int, int);
};
void
read(sqlpp::RowView& row)
{
    auto value = row.get<Value>(0);
}
