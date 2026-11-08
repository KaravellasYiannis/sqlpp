// expected-error: sqlpp: unsupported binding type 'const char*' for argument 1
// expected-error: Fix: use std::string_view{text} or std::string{text}
// unexpected-error: required by the constraints
// unexpected-error: bind_positional_all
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
