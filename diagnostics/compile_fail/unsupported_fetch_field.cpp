// expected-error: sqlpp: unsupported result type for field 'tags'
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
