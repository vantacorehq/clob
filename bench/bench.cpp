#include "clob.hpp"

#include <chrono>
#include <cstdint>
#include <iostream>

namespace {

struct Result {
    double operations_per_second;
    uint64_t checksum;
};

Result run(uint64_t pairs) {
    clob::Book book;
    uint64_t checksum = 0;
    const auto start = std::chrono::steady_clock::now();

    for (uint64_t i = 0; i < pairs; ++i) {
        const uint64_t maker_id = i + 1;
        const uint64_t taker_id = pairs + i + 1;
        const int64_t price = 1000 + static_cast<int64_t>(i % 64);

        book.limit(maker_id, clob::Side::Buy, price, 1);
        const auto report = book.limit_report(taker_id, clob::Side::Sell, 1, 1);
        if (report.status != clob::ExecutionStatus::Filled ||
            report.executed_qty != 1 || report.remaining_qty != 0 ||
            report.trades.size() != 1) {
            std::cerr << "benchmark workload invariant failed at pair " << i << '\n';
            std::exit(1);
        }
        checksum ^= report.trades.front().maker + (report.trades.front().price << 1);
    }

    const auto elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();
    const double operations = static_cast<double>(pairs) * 2.0;
    return {operations / elapsed, checksum};
}

}  // namespace

int main() {
    constexpr uint64_t warmup_pairs = 10000;
    constexpr uint64_t measured_pairs = 250000;

    (void)run(warmup_pairs);
    const Result result = run(measured_pairs);

    std::cout << "clob benchmark\n"
              << "workload: " << measured_pairs << " maker/taker pairs\n"
              << "book operations: " << measured_pairs * 2 << '\n'
              << "throughput: " << static_cast<uint64_t>(result.operations_per_second)
              << " operations/s\n"
              << "checksum: " << result.checksum << '\n';
    return 0;
}
