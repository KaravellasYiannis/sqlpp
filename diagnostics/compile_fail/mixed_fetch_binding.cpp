// expected-error: Cannot mix positional values and sqlpp::arg() named arguments
#include <sqlpp.hpp>

struct Record
{
    int id;
};

void
fetch(sqlpp::Database& database)
{
    auto rows = database.fetch<Record>("SELECT :id AS id WHERE ?", sqlpp::arg("id", 1), true);
}
