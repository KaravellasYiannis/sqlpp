// expected-error: sqlpp: unsupported binding type
// unexpected-error: const char*
// unexpected-error: required by the constraints
#include <sqlpp.hpp>

struct Unsupported {};

void bind(sqlpp::Statement& statement)
{
    auto result = statement.bind(1, Unsupported{});
}
