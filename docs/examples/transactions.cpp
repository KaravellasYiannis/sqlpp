#include "sqlpp.hpp"

#include <cassert>
#include <cstdio>
#include <print>

// [transaction]
// The caller must not already be in a transaction.
sqlpp::Result<void>
addUsers(sqlpp::Database& db, std::string_view first, std::string_view second)
{
    auto begun = db.execute("BEGIN");
    if (!begun) return std::unexpected(std::move(begun.error()));

    auto rollback = [&](sqlpp::Error error) -> sqlpp::Result<void>
    {
        auto rolledBack = db.execute("ROLLBACK");
        if (!rolledBack)
            error.message() += "\nRollback also failed: " + rolledBack.error().toString();
        return std::unexpected(std::move(error));
    };

    for (auto name : {first, second})
    {
        auto inserted = db.execute("INSERT INTO users (name) VALUES (?)", name);
        if (!inserted) return rollback(std::move(inserted.error()));
    }
    auto committed = db.execute("COMMIT");
    if (!committed) return rollback(std::move(committed.error()));
    return {};
}
// [transaction]

struct Count
{
    std::int64_t count;
};

sqlpp::Result<void>
run(sqlpp::Database& db)
{
    auto schema = db.execute("CREATE TABLE users (name TEXT NOT NULL UNIQUE)");
    if (!schema) return std::unexpected(std::move(schema.error()));

    // The second insert fails; rollback must remove the first insert too.
    auto rejected = addUsers(db, "Ada", "Ada");
    assert(!rejected);
    if (!rejected) std::println("Rolled back: {}", rejected.error());
    auto empty = db.fetch<Count>("SELECT count(*) AS count FROM users");
    if (!empty) return std::unexpected(std::move(empty.error()));
    assert(empty->size() == 1 && empty->front().count == 0);

    auto added = addUsers(db, "Ada", "Grace");
    if (!added) return std::unexpected(std::move(added.error()));
    auto saved = db.fetch<Count>("SELECT count(*) AS count FROM users");
    if (!saved) return std::unexpected(std::move(saved.error()));
    assert(saved->size() == 1 && saved->front().count == 2);
    std::println("Committed {} users", saved->front().count);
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
