#include <clob.hpp>

int main() {
    clob::Book book;
    book.limit(1, clob::Side::Sell, 100, 2);
    const auto report = book.limit_report(2, clob::Side::Buy, 100, 1);
    return report.executed_qty == 1 && report.trades.size() == 1 ? 0 : 1;
}
