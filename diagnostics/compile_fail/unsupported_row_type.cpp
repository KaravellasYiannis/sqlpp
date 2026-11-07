// expected-error: sqlpp: unsupported result type
#include <sqlpp.hpp>

struct Unsupported
{
};

void read(const sqlpp::RowView& row)
{
    auto value = row.get<Unsupported>(0);
}

int main()
{
}
