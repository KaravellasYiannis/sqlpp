#pragma once

#include <cstdlib>
#include <iostream>
#include <source_location>
#include <string_view>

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

} // namespace sqlpp_test

/** @brief Checks an expression and reports its source location on failure. */
#define SQLPP_CHECK(expression) \
    ::sqlpp_test::check(static_cast<bool>(expression), #expression)
