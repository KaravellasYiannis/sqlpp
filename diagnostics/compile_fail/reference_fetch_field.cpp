// expected-error: sqlpp: field 'id' must not be a reference
// unexpected-error: must be default constructible
// unexpected-error: unsupported result type
#include <sqlpp.hpp>

struct Row
{
    int& id;
};
void
fetch(sqlpp::Database& db)
{
    auto rows = db.fetch<Row>("SELECT 1 AS id");
}
