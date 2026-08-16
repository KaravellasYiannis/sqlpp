#include "test.hpp"
#include <sqlpp/database.hpp>

int main()
{
    auto database = sqlpp::Database::open(":memory:");
    SQLPP_CHECK(database);
}
