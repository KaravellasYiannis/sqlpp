#pragma once

#include <sqlpp.hpp>

#include <gtest/gtest.h>

#include <utility>

namespace sqlpp_test
{
// Both test translation units instantiate fetch for the same reflected type.
struct IdRow
{
    int id;
};
} // namespace sqlpp_test

#define ASSERT_SQLPP_OK(variable, expression)                                                      \
    auto variable##Result = (expression);                                                          \
    ASSERT_TRUE(variable##Result) << variable##Result.error();                                      \
    auto variable = std::move(*variable##Result)
