#include <sqlpp/sqlite_adapter.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace
{

struct unsupported_type
{
};

static_assert(sqlpp::bindable<std::nullptr_t>);
static_assert(sqlpp::bindable<std::nullopt_t>);
static_assert(sqlpp::bindable<bool>);
static_assert(sqlpp::bindable<short>);
static_assert(sqlpp::bindable<int>);
static_assert(sqlpp::bindable<long long>);
static_assert(sqlpp::bindable<unsigned int>);
static_assert(sqlpp::bindable<std::uint64_t>);
static_assert(sqlpp::bindable<float>);
static_assert(sqlpp::bindable<double>);
static_assert(sqlpp::bindable<std::string>);
static_assert(sqlpp::bindable<std::string_view>);
static_assert(sqlpp::bindable<decltype("Alice")>);
static_assert(!sqlpp::bindable<const char*>);
static_assert(!sqlpp::bindable<unsupported_type>);

static_assert(sqlpp::readable<std::int64_t>);
static_assert(sqlpp::readable<double>);
static_assert(sqlpp::readable<bool>);
static_assert(sqlpp::readable<std::string>);
static_assert(sqlpp::readable<sqlpp::Blob>);
static_assert(!sqlpp::readable<std::string_view>);
static_assert(sqlpp::readable<std::uint64_t>);

static_assert(sqlpp::bindable<std::optional<std::int64_t>>);
static_assert(sqlpp::readable<std::optional<std::int64_t>>);
static_assert(sqlpp::bindable<std::optional<std::string>>);
static_assert(sqlpp::readable<std::optional<std::string>>);
static_assert(sqlpp::bindable<std::optional<sqlpp::Blob>>);
static_assert(sqlpp::readable<std::optional<sqlpp::Blob>>);

static_assert(sqlpp::readable<short>);
static_assert(sqlpp::readable<int>);
static_assert(sqlpp::readable<long>);
static_assert(sqlpp::readable<long long>);

// Keeps the public bindable/readable concepts aligned with the supported types.
TEST(AdapterTest, CompileTimeContracts)
{
    SUCCEED();
}

} // namespace
