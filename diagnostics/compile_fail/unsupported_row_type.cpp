#include <sqlpp/row_view.hpp>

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
