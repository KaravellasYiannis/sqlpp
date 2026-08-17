#include <sqlpp/database.hpp>

#include "test.hpp"

#include <cstdint>
#include <string_view>
#include <type_traits>

namespace
{

// Test case: Bind and read every supported SQL value category.
void test_bind_and_read_values()
{
    auto database = sqlpp::Database::open(":memory:");
    // The test requires an isolated database connection.
    SQLPP_CHECK(database);
    // Creating the table for all supported column types must succeed.
    SQLPP_CHECK(database->execute(
        "CREATE TABLE values_table (number INTEGER, ratio REAL, text TEXT, "
        "nullable TEXT)"));

    const std::int64_t expected_number = 5'000'000'000;
    const double expected_ratio = 1.5;
    const std::string_view expected_text = "hello";

    auto insert_result = database->execute(
        "INSERT INTO values_table VALUES (:number, :ratio, :text, :nullable)",
        sqlpp::arg("number", expected_number),
        sqlpp::arg("ratio", expected_ratio),
        sqlpp::arg("text", expected_text),
        sqlpp::arg("nullable", nullptr));
    // Inserting integer, real, text, and null named arguments must succeed.
    SQLPP_CHECK(insert_result);

    auto query = database->query(
        "SELECT number, ratio, text, nullable FROM values_table "
        "WHERE number = :number",
        sqlpp::arg("number", expected_number));
    // Preparing the query and binding its named filter must succeed.
    SQLPP_CHECK(query);
    // The prepared result must expose all four selected columns.
    SQLPP_CHECK(query->column_count() == 4);

    auto first_step = query->step();
    // The first step must make the inserted row available.
    SQLPP_CHECK(first_step && *first_step);
    // The integer accessor must preserve a value larger than 32 bits.
    SQLPP_CHECK(query->column_int64(0) == expected_number);
    // The floating-point accessor must return the inserted ratio.
    SQLPP_CHECK(query->column_double(1) == expected_ratio);
    // The text accessor must return the inserted text.
    SQLPP_CHECK(query->column_text(2) == expected_text);
    // The null accessor must recognize the bound SQL NULL value.
    SQLPP_CHECK(query->column_is_null(3));
    // Column metadata must expose the selected column name.
    SQLPP_CHECK(query->column_name(0) == "number");
}

// Test case: Detect completion and reset a statement for reuse.
void test_step_completion_and_reset()
{
    auto database = sqlpp::Database::open(":memory:");
    // The test requires an isolated database connection.
    SQLPP_CHECK(database);

    auto query = database->query("SELECT 1");
    // Preparing the single-row query must succeed.
    SQLPP_CHECK(query);

    auto first_step = query->step();
    // The first step must produce the query's only row.
    SQLPP_CHECK(first_step && *first_step);

    auto completion_step = query->step();
    // The next step must report successful completion with no row.
    SQLPP_CHECK(completion_step && !*completion_step);

    auto reset_result = query->reset();
    // Resetting a completed statement and clearing its bindings must succeed.
    SQLPP_CHECK(reset_result);

    auto repeated_step = query->step();
    // A reset statement must execute from the beginning again.
    SQLPP_CHECK(repeated_step && *repeated_step);
}

// Test case: Report an unknown named parameter.
void test_bind_unknown_parameter()
{
    auto database = sqlpp::Database::open(":memory:");
    // The test requires an isolated database connection.
    SQLPP_CHECK(database);

    auto statement = database->prepare("SELECT :known");
    // Preparing a statement with a named parameter must succeed.
    SQLPP_CHECK(statement);

    auto bind_result = statement->bind("missing", std::int32_t{1});
    // Binding a name absent from the SQL statement must fail.
    SQLPP_CHECK(!bind_result);
    // An unknown named parameter must be reported as SQLITE_RANGE.
    SQLPP_CHECK(bind_result.error().code == SQLITE_RANGE);
}

// Test case: Keep a statement usable after its Database wrapper is destroyed.
void test_statement_outlives_database()
{
    auto prepare_with_temporary_database = []()
    {
        auto temporary_database = sqlpp::Database::open(":memory:");
        // Opening the temporary database for the lifetime test must succeed.
        SQLPP_CHECK(temporary_database);
        return temporary_database->prepare("SELECT 33");
    };

    auto statement = prepare_with_temporary_database();
    // Preparing the statement before its Database is destroyed must succeed.
    SQLPP_CHECK(statement);

    auto first_step = statement->step();
    // The statement must remain executable after the Database wrapper is gone.
    SQLPP_CHECK(first_step && *first_step);
    // The surviving statement must still return the prepared result value.
    SQLPP_CHECK(statement->column_int64(0) == 33);
}

void test_bind_by_index()
{
    auto database = sqlpp::Database::open(":memory:");

    auto statement = database->prepare("SELECT ?, ?");
    SQLPP_CHECK(statement);
    SQLPP_CHECK(statement->column_count() == 2);

    auto zero_index = statement->bind(0, std::int64_t{42});
    SQLPP_CHECK(!zero_index);
    SQLPP_CHECK(zero_index.error().code == SQLITE_RANGE);

    auto excessive_index = statement->bind(3, std::int64_t{42});
    SQLPP_CHECK(!excessive_index);
    SQLPP_CHECK(excessive_index.error().code == SQLITE_RANGE);


    SQLPP_CHECK(statement->bind(1, std::int64_t{42}));
    SQLPP_CHECK(statement->bind(2, std::string_view{"indexed"}));

    auto row = statement->step();
    SQLPP_CHECK(row && *row);

    SQLPP_CHECK(statement->column_int64(0) == 42);
    SQLPP_CHECK(statement->column_text(1) == "indexed");
}

void test_runtime_string_type_check()
{

    auto database = sqlpp::Database::open(":memory:");
    auto text_statement = database->prepare("SELECT ?, ?, ?");

    SQLPP_CHECK(text_statement);

    std::string owned = "owned";
    std::string_view viewed = "viewed";

    SQLPP_CHECK(text_statement->bind(1, owned));
    SQLPP_CHECK(text_statement->bind(2, viewed));
    SQLPP_CHECK(text_statement->bind(3, "literal"));

    auto text_row = text_statement->step();
    SQLPP_CHECK(text_row && *text_row);

    SQLPP_CHECK(text_statement->column_text(0) == "owned");
    SQLPP_CHECK(text_statement->column_text(1) == "viewed");
    SQLPP_CHECK(text_statement->column_text(2) == "literal");
}

void test_runtime_bool()
{
    auto database = sqlpp::Database::open(":memory:");
    SQLPP_CHECK(database);

    auto statement = database->prepare("SELECT ?, ?");

    SQLPP_CHECK(statement);

    SQLPP_CHECK(statement->bind(1, true));
    SQLPP_CHECK(statement->bind(2, false));

    auto row = statement->step();
    SQLPP_CHECK(row && *row);

    SQLPP_CHECK(statement->column_int64(0) == 1);
    SQLPP_CHECK(statement->column_int64(1) == 0);
}

void test_bind_unsigned_integer()
{
    auto database = sqlpp::Database::open(":memory:");
    SQLPP_CHECK(database);

    auto statement = database->prepare("SELECT ?");
    SQLPP_CHECK(statement);

    const auto maximum =
        static_cast<std::uint64_t>(
            std::numeric_limits<std::int64_t>::max());

    SQLPP_CHECK(statement->bind(1, maximum));

    auto row = statement->step();
    SQLPP_CHECK(row && *row);

    SQLPP_CHECK(
        statement->column_int64(0)
        == std::numeric_limits<std::int64_t>::max());
}

void test_reject_oversized_unsigned_integer()
{
    auto database = sqlpp::Database::open(":memory:");
    SQLPP_CHECK(database);

    auto statement = database->prepare("SELECT ?");
    SQLPP_CHECK(statement);

    const std::uint64_t oversized =
        static_cast<std::uint64_t>(
            std::numeric_limits<std::int64_t>::max())
        + 1;

    auto result = statement->bind(1, oversized);

    SQLPP_CHECK(!result);
    SQLPP_CHECK(result.error().code == SQLITE_TOOBIG);
    SQLPP_CHECK(
        result.error().message
        == "Value is too large for an SQLite INTEGER");
}

void test_execute_with_positional_arguments()
{
    auto database = sqlpp::Database::open(":memory:");
    SQLPP_CHECK(database);

    SQLPP_CHECK(database->execute(
        "CREATE TABLE users ("
        "name TEXT, "
        "age INTEGER, "
        "active INTEGER)"));

    auto inserted = database->execute(
        "INSERT INTO users(name, age, active) "
        "VALUES (?, ?, ?)",
        "Alice",
        28,
        true);

    SQLPP_CHECK(inserted);

    auto query = database->query(
        "SELECT name, age, active "
        "FROM users WHERE name = ?",
        "Alice");

    SQLPP_CHECK(query);

    auto row = query->step();
    SQLPP_CHECK(row && *row);

    SQLPP_CHECK(query->column_text(0) == "Alice");
    SQLPP_CHECK(query->column_int64(1) == 28);
    SQLPP_CHECK(query->column_int64(2) == 1);
    
}

void test_reject_wrong_positional_argument_count()
{
    auto database = sqlpp::Database::open(":memory:");
    SQLPP_CHECK(database);

    auto too_few = database->execute(
        "SELECT ?, ?",
        1);

    SQLPP_CHECK(!too_few);
    SQLPP_CHECK(too_few.error().code == SQLITE_RANGE);
    SQLPP_CHECK(too_few.error().message == "Expected: 2 SQL parameter(s), recieved: 1");

    auto too_many = database->execute(
        "SELECT ?",
        1,
        2);

    SQLPP_CHECK(!too_many);
    SQLPP_CHECK(too_many.error().code == SQLITE_RANGE);
}


} // namespace

/**
 * @brief Runs the independently scoped Statement test cases.
 * @return Zero when every test case succeeds.
 */
int main()
{
    test_bind_and_read_values();
    test_step_completion_and_reset();
    test_bind_unknown_parameter();
    test_statement_outlives_database();
    test_bind_by_index();
    test_runtime_string_type_check();
    test_runtime_bool();
    test_reject_oversized_unsigned_integer();
    test_bind_unsigned_integer();
    test_execute_with_positional_arguments();
    test_reject_wrong_positional_argument_count();

    static_assert(!std::is_default_constructible_v<sqlpp::Statement>);
    static_assert(!std::is_copy_constructible_v<sqlpp::Statement>);
    static_assert(std::is_move_constructible_v<sqlpp::Statement>);

    struct unsupported_type{};
    static_assert(sqlpp::bindable<std::int64_t>);
    static_assert(!sqlpp::bindable<unsupported_type>);
    static_assert(sqlpp::bindable<std::string>);
    static_assert(sqlpp::bindable<std::string_view>);
    static_assert(sqlpp::bindable<const char*>);
    static_assert(sqlpp::bindable<decltype("Alice")>);
    static_assert(sqlpp::bindable<bool>);

    static_assert(sqlpp::bindable<short>);
    static_assert(sqlpp::bindable<int>);
    static_assert(sqlpp::bindable<long>);
    static_assert(sqlpp::bindable<long long>);

    static_assert(sqlpp::bindable<float>);
    static_assert(sqlpp::bindable<double>);
    static_assert(sqlpp::bindable<long double>);

    static_assert(sqlpp::bindable<bool>);

    static_assert(sqlpp::bindable<unsigned int>);
    static_assert(sqlpp::bindable<std::uint64_t>);
}
