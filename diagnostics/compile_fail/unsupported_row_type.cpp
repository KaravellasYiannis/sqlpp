#include <sqlpp/row_view.hpp>

struct Unsupported
{
};

void read(const sqlpp::RowView& row)
{
    [[maybe_unused]] auto value = row.get<Unsupported>(0);
}

int main()
{
}
