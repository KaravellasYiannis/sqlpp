#pragma once

#include <sqlpp/error.hpp>

#include <gtest/gtest.h>

#include <utility>

#define ASSERT_SQLPP_OK(variable, expression)                             \
    auto variable##_result = (expression);                              \
    ASSERT_TRUE(variable##_result)                                      \
        << sqlpp::format_error(variable##_result.error());              \
    auto variable = std::move(*variable##_result)
