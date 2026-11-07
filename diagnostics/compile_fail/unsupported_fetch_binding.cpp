// expected-error: sqlpp: unsupported binding type
#include <sqlpp.hpp>

struct Record
{
    int id;
};

void
fetch(sqlpp::Database& database, const char* text)
{
    auto rows = database.fetch<Record>("SELECT ? AS id", text);
}
