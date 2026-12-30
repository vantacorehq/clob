#include "clob.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

struct Result {
    double seconds;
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
        checksum ^= report.trades.front().maker + (static_cast<uint64_t>(report.trades.front().price) << 1);
    }

    const auto elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - start).count();
    return {elapsed, checksum};
}

double percentile(const std::vector<double>& sorted, double fraction) {
    const auto index = static_cast<std::size_t>(
        std::ceil(fraction * static_cast<double>(sorted.size() - 1)));
    return sorted[index];
}

}  // namespace

int main() {
    constexpr uint64_t warmup_pairs = 10000;
    constexpr uint64_t measured_pairs = 250000;
    constexpr std::size_t warmups = 3;
    constexpr std::size_t samples = 21;
    constexpr double operations_per_pair = 2.0;

    for (std::size_t i = 0; i < warmups; ++i) {
        (void)run(warmup_pairs);
    }

    std::vector<double> throughputs;
    std::vector<double> latencies_ns_per_operation;
    throughputs.reserve(samples);
    latencies_ns_per_operation.reserve(samples);
    uint64_t expected_checksum = 0;
    for (std::size_t i = 0; i < samples; ++i) {
        const Result result = run(measured_pairs);
        if (i == 0) {
            expected_checksum = result.checksum;
        } else if (result.checksum != expected_checksum) {
            std::cerr << "benchmark checksum changed between samples\n";
            return 1;
        }
        throughputs.push_back(
            static_cast<double>(measured_pairs) * operations_per_pair / result.seconds);
        latencies_ns_per_operation.push_back(
            result.seconds * 1e9 /
            (static_cast<double>(measured_pairs) * operations_per_pair));
    }

    std::sort(throughputs.begin(), throughputs.end());
    std::sort(latencies_ns_per_operation.begin(), latencies_ns_per_operation.end());
    std::cout << "benchmark=clob-maker-taker\n"
              << "pairs_per_sample=" << measured_pairs << '\n'
              << "book_operations_per_sample=" << measured_pairs * 2 << '\n'
              << "warmups=" << warmups << '\n'
              << "samples=" << samples << '\n'
              << "architecture=" << 
#if defined(__x86_64__) || defined(_M_X64)
                 "x86_64"
#elif defined(__aarch64__) || defined(_M_ARM64)
                 "aarch64"
#else
                 "other"
#endif
              << '\n'
              << "compiler=" << 
#if defined(__clang__)
                 "clang"
#elif defined(__GNUC__)
                 "gcc"
#elif defined(_MSC_VER)
                 "msvc"
#else
                 "unknown"
#endif
              << '\n'
              << "throughput_p50_ops_per_second="
              << static_cast<uint64_t>(percentile(throughputs, 0.50)) << '\n'
              << "latency_p50_ns_per_operation="
              << percentile(latencies_ns_per_operation, 0.50) << '\n'
              << "latency_p99_ns_per_operation="
              << percentile(latencies_ns_per_operation, 0.99) << '\n'
              << "throughput_at_p99_latency_ops_per_second="
              << static_cast<uint64_t>(1e9 / percentile(latencies_ns_per_operation, 0.99)) << '\n'
              << "checksum=" << expected_checksum << '\n';
    return 0;
}
