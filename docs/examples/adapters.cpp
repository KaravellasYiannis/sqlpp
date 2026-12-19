#include "sqlpp.hpp"

#include <cstdio>
#include <print>

enum class Priority : int
{
    low = 0,
    normal = 1,
    high = 2
};

template <>
struct sqlpp::sqlite_adapter<Priority>
{
    static sqlpp::AdapterResult<void> bind(sqlite3_stmt* statement, int index, Priority priority)
    {
        switch (priority)
        {
        case Priority::low:
        case Priority::normal:
        case Priority::high:
            return sqlpp::sqlite_adapter<int>::bind(statement, index, static_cast<int>(priority));
        }
        return std::unexpected(sqlpp::AdapterError::conversionFailure("Unknown priority"));
    }

    static sqlpp::AdapterResult<Priority> read(sqlite3_stmt* statement, int column, int storageType)
    {
        auto value = sqlpp::sqlite_adapter<int>::read(statement, column, storageType);
        if (!value) return std::unexpected(std::move(value.error()));
        switch (*value)
        {
        case 0:
            return Priority::low;
        case 1:
            return Priority::normal;
        case 2:
            return Priority::high;
        default:
            return std::unexpected(
                sqlpp::AdapterError::conversionFailure("Unknown priority"));
        }
    }
};

struct Setting
{
    Priority priority;
};

int
main()
{
    auto db = sqlpp::Database::open(":memory:");
    if (!db)
    {
        std::println(stderr, "{}", db.error());
        return 1;
    }
    auto settings = db->fetch<Setting>("SELECT ? AS priority", Priority::high);
    if (!settings)
    {
        std::println(stderr, "{}", settings.error());
        return 1;
    }
    for (const auto& setting : *settings)
        std::println("Priority: {}", static_cast<int>(setting.priority));
}
