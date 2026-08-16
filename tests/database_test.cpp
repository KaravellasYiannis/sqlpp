#include <sqlpp/database.hpp>

#include "test.hpp"

#include <type_traits>
#include <utility>

namespace
{

// Test case: Open an in-memory database.
void test_open_database()
{
    auto database = sqlpp::Database::open(":memory:");

    // Opening a valid in-memory database must succeed.
    SQLPP_CHECK(database);
    // A successfully opened database must expose its live SQLite handle.
    SQLPP_CHECK(database->native_handle() != nullptr);
}

// Test case: Execute valid SQL.
void test_execute_valid_sql()
{
    auto database = sqlpp::Database::open(":memory:");
    // The test requires an isolated database connection.
    SQLPP_CHECK(database);

    auto result = database->execute(
        "CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT NOT NULL)");

    // Executing valid schema SQL must complete without an error.
    SQLPP_CHECK(result);
}

// Test case: Report an error for invalid SQL.
void test_execute_invalid_sql()
{
    auto database = sqlpp::Database::open(":memory:");
    // The test requires an isolated database connection.
    SQLPP_CHECK(database);

    auto result = database->execute("not valid sql");

    // Invalid SQL must produce an execution error.
    SQLPP_CHECK(!result);
    // The execution error must include a non-success SQLite result code.
    SQLPP_CHECK(result.error().code != 0);
    // The execution error must include a diagnostic message.
    SQLPP_CHECK(!result.error().message.empty());
}

// Test case: Transfer connection ownership by moving a Database.
void test_move_database()
{
    auto source = sqlpp::Database::open(":memory:");
    // The source database must be open before it can be moved.
    SQLPP_CHECK(source);

    sqlpp::Database destination = std::move(*source);

    // Moving a database must transfer the live SQLite handle.
    SQLPP_CHECK(destination.native_handle() != nullptr);
    // The moved-from database must relinquish its SQLite handle.
    SQLPP_CHECK(source->native_handle() == nullptr);
}

// Test case: Prepare exactly one valid SQL statement.
void test_prepare_valid_statement()
{
    auto database = sqlpp::Database::open(":memory:");
    // The test requires an isolated database connection.
    SQLPP_CHECK(database);

    auto statement = database->prepare("SELECT 1");

    // Preparing one valid SQL statement must succeed.
    SQLPP_CHECK(statement);
}

// Test case: Reject SQL that contains no statement.
void test_reject_missing_statement()
{
    auto database = sqlpp::Database::open(":memory:");
    // The test requires an isolated database connection.
    SQLPP_CHECK(database);

    auto empty_result = database->prepare("");
    // Empty SQL must be rejected because it contains no statement.
    SQLPP_CHECK(!empty_result);
    // An empty-SQL failure must identify preparation as the operation.
    SQLPP_CHECK(empty_result.error().operation == "prepare");

    auto whitespace_result = database->prepare("   \n\t");
    // Whitespace-only SQL must also be rejected as an absent statement.
    SQLPP_CHECK(!whitespace_result);
}

// Test case: Distinguish additional statements from trailing comments.
void test_enforce_single_statement()
{
    auto database = sqlpp::Database::open(":memory:");
    // The test requires an isolated database connection.
    SQLPP_CHECK(database);

    auto multiple_result = database->prepare("SELECT 1; SELECT 2");
    // Preparing more than one SQL statement at once must fail.
    SQLPP_CHECK(!multiple_result);
    // The failure must explain the exactly-one-statement requirement.
    SQLPP_CHECK(
        multiple_result.error().message == "Expected exactly one SQL statement");

    auto comment_result = database->prepare(
        "SELECT 1; -- this is only a comment");
    // A trailing comment must not be interpreted as another SQL statement.
    SQLPP_CHECK(comment_result);
}

// Test case: Check if sql returns rows when we are not supposed to get rows
void test_execute_rejects_rows()
{
    auto database = sqlpp::Database::open(":memory:");
    SQLPP_CHECK(database);

    auto result = database->execute("SELECT 1");
    SQLPP_CHECK(!result);
    SQLPP_CHECK(result.error().code == SQLITE_MISUSE);
    SQLPP_CHECK(result.error().operation == "execute");
    SQLPP_CHECK(result.error().sql == "SELECT 1");
}

// Test case: We should only process one sql item per execute call
void test_execute_rejects_multiple_statements()
{
    auto database = sqlpp::Database::open(":memory:");
    SQLPP_CHECK(database);

    auto result = database->execute(
        "CREATE TABLE first_table(id INTEGER);"
        "CREATE TABLE second_table(id INTEGER)");

    SQLPP_CHECK(!result);
    SQLPP_CHECK(
        result.error().message
        == "Expected exactly one SQL statement");
}

static_assert(!std::is_default_constructible_v<sqlpp::Database>);
static_assert(!std::is_copy_constructible_v<sqlpp::Database>);
static_assert(std::is_move_constructible_v<sqlpp::Database>);

} // namespace

/**
 * @brief Runs the independently scoped Database test cases.
 * @return Zero when every test case succeeds.
 */
int main()
{
    test_open_database();
    test_execute_valid_sql();
    test_execute_invalid_sql();
    test_move_database();
    test_prepare_valid_statement();
    test_reject_missing_statement();
    test_enforce_single_statement();
    test_execute_rejects_rows();
    test_execute_rejects_multiple_statements();
}
