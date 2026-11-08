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
    auto variable##_result = (expression);                                                         \
    ASSERT_TRUE(variable##_result) << variable##_result.error();                                   \
    auto variable = std::move(*variable##_result)
