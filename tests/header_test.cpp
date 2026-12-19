// Compiled separately from the main suite to check inclusion across files.
#include <sqlpp.hpp>
#include <sqlpp.hpp>

#include "test.hpp"

struct UserId
{
    int value;
};

template <>
struct sqlpp::sqlite_adapter<UserId>
{
    static sqlpp::AdapterResult<void> bind(sqlite3_stmt* statement, int index, const UserId& id)
    {
        return sqlpp::sqlite_adapter<int>::bind(statement, index, id.value);
    }

    static sqlpp::AdapterResult<UserId> read(sqlite3_stmt* statement, int column, int storageType)
    {
        auto value = sqlpp::sqlite_adapter<int>::read(statement, column, storageType);
        if (!value)
        {
            return std::unexpected(value.error());
        }
        return UserId{*value};
    }
};

TEST(HeaderTest, SupportsCustomAdaptersInAnotherTranslationUnit)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(statement, database.query("SELECT ?", UserId{42}));
    ASSERT_SQLPP_OK(stepped, statement.step());
    ASSERT_TRUE(stepped);
    ASSERT_SQLPP_OK(row, statement.currentRow());
    ASSERT_SQLPP_OK(id, row.get<UserId>(0));
    EXPECT_EQ(id.value, 42);
}

TEST(HeaderTest, FetchesCustomFieldTypesInAnotherTranslationUnit)
{
    struct Record
    {
        UserId id;
        std::string name;
    };
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(rows,
                    database.fetch<Record>("SELECT ? AS id, ? AS name", UserId{42}, "custom"));
    ASSERT_EQ(rows.size(), 1);
    EXPECT_EQ(rows[0].id.value, 42);
    EXPECT_EQ(rows[0].name, "custom");
}

TEST(HeaderTest, SharesReflectedTypesAcrossTranslationUnits)
{
    ASSERT_SQLPP_OK(database, sqlpp::Database::open(":memory:"));
    ASSERT_SQLPP_OK(rows, database.fetch<sqlpp_test::IdRow>("SELECT 42 AS id"));
    ASSERT_EQ(rows.size(), 1);
    EXPECT_EQ(rows[0].id, 42);
}
