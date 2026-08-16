#include <sqlpp/database.hpp>

#include "test.hpp"
#include <utility>

int main()
{
    auto opened = sqlpp::Database::open(":memory:");
    SQLPP_CHECK(opened);
    SQLPP_CHECK(opened->native_handle() != nullptr);

    auto created = opened->execute(
        "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT NOT NULL)");
    SQLPP_CHECK(created);

    auto invalid = opened->execute("not valid sql");
    SQLPP_CHECK(!invalid);
    SQLPP_CHECK(invalid.error().code != 0);
    SQLPP_CHECK(!invalid.error().message.empty());

    sqlpp::Database moved = std::move(*opened);
    SQLPP_CHECK(moved.native_handle() != nullptr);
    SQLPP_CHECK(opened->native_handle() == nullptr);

    auto prepared = moved.prepare("SELECT 1");
    SQLPP_CHECK(prepared);

    static_assert(!std::is_default_constructible_v<sqlpp::Database>);
    static_assert(!std::is_copy_constructible_v<sqlpp::Database>);
    static_assert(std::is_move_constructible_v<sqlpp::Database>);
}
