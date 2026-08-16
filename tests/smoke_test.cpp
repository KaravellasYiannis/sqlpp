#include <sqlpp/database.hpp>

#include "test.hpp"

namespace
{

// Test case: Link the public API and open a database.
void test_public_api_smoke_case()
{
    auto database = sqlpp::Database::open(":memory:");

    // The linked public API must successfully open an in-memory database.
    SQLPP_CHECK(database);
}

} // namespace

/**
 * @brief Runs the public API smoke test case.
 * @return Zero when the test case succeeds.
 */
int main()
{
    test_public_api_smoke_case();
}
