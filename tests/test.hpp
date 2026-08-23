#pragma once

#include <sqlpp/database.hpp>

#include <cstdlib>
#include <iostream>
#include <source_location>
#include <string_view>
#include <utility>

namespace sqlpp_test
{

/**
 * @brief Terminates the current test when a checked condition is false.
 * @param condition Result of the expression being checked.
 * @param expression Source text of the checked expression.
 * @param location Call site captured for failure diagnostics.
 */
inline void check(
    bool condition,
    std::string_view expression,
    std::source_location location = std::source_location::current())
{
    if (condition)
    {
        return;
    }

    std::cerr
        << location.file_name()
        << ':'
        << location.line()
        << ": check failed: "
        << expression
        << '\n';

    std::exit(EXIT_FAILURE);
}

template<typename T>
T require(
    sqlpp::Result<T> result,
    std::string_view expression,
    std::source_location location = std::source_location::current())
{
    if (!result)
    {
        std::cerr
            << location.file_name()
            << ':'
            << location.line()
            << ": requirement failed: "
            << expression
            << ": "
            << sqlpp::format_error(result.error())
            << '\n';

        std::exit(EXIT_FAILURE);
    }

    return std::move(*result);
}

inline sqlpp::Database open_memory_database(
    std::source_location location = std::source_location::current())
{
    return require(
        sqlpp::Database::open(
            ":memory:",
            {.location = location}),
        "Database::open(\":memory:\")",
        location);
}

} // namespace sqlpp_test

/** @brief Checks an expression and reports its source location on failure. */
#define SQLPP_CHECK(expression) \
    ::sqlpp_test::check(static_cast<bool>(expression), #expression)

#define SQLPP_REQUIRE(expression) \
    ::sqlpp_test::require((expression), #expression)
