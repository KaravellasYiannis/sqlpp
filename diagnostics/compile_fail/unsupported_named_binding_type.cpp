// expected-error: sqlpp: unsupported binding type
#include <sqlpp.hpp>

struct Unsupported {};

void bind(sqlpp::Statement& statement)
{
    auto result = statement.bind("value", Unsupported{});
}
