#include "sqlpp.hpp"

#include <cstdio>
#include <print>

struct User
{
    std::int64_t id;
    std::string name;
    std::optional<std::string> email;
};

sqlpp::Result<void>
run(sqlpp::Database& db)
{
    auto schema = db.execute(
        "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT NOT NULL, email TEXT)");
    if (!schema) return std::unexpected(std::move(schema.error()));

    auto users = db.fetch<User>(
        "INSERT INTO users (name, email) VALUES (:name, :email) RETURNING id, name, email",
        sqlpp::arg("name", "Ada"),
        sqlpp::arg("email", std::nullopt));
    if (!users) return std::unexpected(std::move(users.error()));

    for (const auto& user : *users)
        std::println("{}: {} ({})", user.id, user.name, user.email.value_or("no email"));
    return {};
}

int
main()
{
    auto db = sqlpp::Database::open(":memory:");
    if (!db)
    {
        std::println(stderr, "{}", db.error());
        return 1;
    }
    auto result = run(*db);
    if (!result)
    {
        std::println(stderr, "{}", result.error());
        return 1;
    }
}
