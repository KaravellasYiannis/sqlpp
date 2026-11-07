// expected-error: sqlpp: fetched structs must not have base classes
#include <sqlpp.hpp>

struct Base
{
    int id;
};
struct Record : Base
{
    int extra;
};

void
fetch(sqlpp::Database& database)
{
    auto rows = database.fetch<Record>("SELECT 1 AS id, 2 AS extra");
}
