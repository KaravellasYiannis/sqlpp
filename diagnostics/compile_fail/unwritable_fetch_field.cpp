// expected-error: sqlpp: field 'id' must be writable
#include <sqlpp.hpp>

struct Record
{
    const int id{};
};

void
fetch(sqlpp::Database& database)
{
    auto rows = database.fetch<Record>("SELECT 1 AS id");
}
