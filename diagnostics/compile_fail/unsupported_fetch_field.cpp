// expected-error: sqlpp: unsupported result type for field 'tags'
// expected-error: in 'Record'
// expected-error: vector<int
// expected-error: read(sqlite3_stmt*, int, int) returning sqlpp::AdapterResult<T>
// unexpected-error: required by the constraints
#include <sqlpp.hpp>

struct Record
{
    std::vector<int> tags;
};

void
fetch(sqlpp::Database& database)
{
    auto rows = database.fetch<Record>("SELECT 1 AS tags");
}
