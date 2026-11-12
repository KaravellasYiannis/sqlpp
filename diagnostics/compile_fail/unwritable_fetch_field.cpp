// expected-error: sqlpp: field 'ID' must be writable
#include <sqlpp.hpp>

struct Record
{
    const int ID{};
};

void
fetch(sqlpp::Database& database)
{
    auto rows = database.fetch<Record>("SELECT 1 AS ID");
}
