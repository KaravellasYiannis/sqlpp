// expected-error: sqlpp: fetch<T> requires a public aggregate struct
#include <sqlpp.hpp>

class Record
{
    int id;
};

void
fetch(sqlpp::Database& database)
{
    auto rows = database.fetch<Record>("SELECT 1 AS id");
}
