// expected-error: sqlpp: field 'id' must not be a bit-field
// unexpected-error: unsupported result type
#include <sqlpp.hpp>

struct Row
{
    unsigned int id : 3;
};
void
fetch(sqlpp::Database& db)
{
    auto rows = db.fetch<Row>("SELECT 1 AS id");
}
