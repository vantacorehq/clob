# CLOB

[![CI](https://github.com/vantacorehq/clob/actions/workflows/ci.yml/badge.svg)](https://github.com/vantacorehq/clob/actions/workflows/ci.yml) ![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white) ![License: AGPL-3.0-only](https://img.shields.io/badge/License-AGPL--3.0--only-blue)

**A deterministic C++17 limit order book with price-time priority, integer price ticks, and explicit execution semantics.**

<p align="center">
  <img src="docs/architecture.svg" alt="CLOB order book architecture and matching flow" width="100%">
</p>

CLOB is a compact matching-engine component for applications that need a predictable in-memory limit order book. It maintains bid and ask queues, matches incoming orders against the best available resting liquidity, and preserves FIFO priority among orders at the same price.

The implementation uses integer prices and quantities throughout. Matching decisions do not depend on floating-point arithmetic.

## Core model

- **Price-time priority.** Better prices execute first; orders at the same price execute in arrival order.
- **Maker-price execution.** Each trade is priced at the resting order's limit.
- **Explicit time-in-force.** GTC, IOC, and FOK have distinct, documented remainder and rejection behavior.
- **Indexed cancellation.** A resting order can be cancelled by ID; unknown IDs return `false`.
- **Maintained level totals.** Aggregate quantity is updated on insert, execution, and cancellation; `qty_at` is constant-time.
- **Deterministic state.** The book's matching behavior is defined by integer values and explicit ordering rules.

## Order behavior

| Incoming order | Matching behavior | Unfilled quantity |
| --- | --- | --- |
| GTC limit | Matches eligible opposite-side orders, then rests any remainder | Added to the back of its price queue |
| IOC limit | Matches eligible liquidity immediately | Cancelled; never rests |
| FOK limit | Executes only if the entire quantity is available within the limit | If not fully fillable, no trades are produced and the book is unchanged |
| Market | Consumes available opposite-side liquidity | Never rests |

For a buy limit, eligible asks are priced at or below the limit and are consumed from lowest to highest. For a sell limit, eligible bids are priced at or above the limit and are consumed from highest to lowest.

Resting order IDs must be unique. An ID becomes available again after its order is fully filled or cancelled.

## Execution reports

The `limit_report` and `market_report` APIs return an `ExecutionReport` together with the individual trades. The report exposes:

- order ID and requested quantity;
- executed and remaining quantities;
- whether an unfilled remainder is resting;
- an `ExecutionStatus`: `Filled`, `Resting`, `CancelledRemainder`, or `Unfilled`.

This makes the outcome of IOC cancellation and FOK rejection observable without changing the existing `limit` and `market` trade-vector APIs.

```cpp
auto report = book.limit_report(
    2,
    clob::Side::Buy,
    100,
    5,
    clob::TimeInForce::Ioc
);

if (report.status == clob::ExecutionStatus::CancelledRemainder) {
    // executed_qty was filled; remaining_qty was not added to the book.
}
```

## Quick start

```cpp
#include "clob.hpp"

int main() {
    clob::Book book;

    // Resting maker: sell 5 units at tick 100.
    book.limit(1, clob::Side::Sell, 100, 5);

    // Incoming taker: buy 2 units at tick 100.
    auto trades = book.limit(2, clob::Side::Buy, 100, 2);

    // One trade: taker 2, maker 1, price 100, quantity 2.
    return trades.size() == 1 ? 0 : 1;
}
```

## Build and test

Requirements: a C++17 compiler and CMake or Make.

Using the project Makefile:

```sh
make test
make bench
```

Using CMake:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --output-on-failure
```

To omit the benchmark executable:

```sh
cmake -S . -B build -DCLOB_BUILD_BENCHMARKS=OFF
```

The benchmark runs a deterministic maker/taker workload, validates execution reports, and prints p50 throughput, p50/p99 per-operation latency, throughput at the p99-latency sample, and a workload checksum over 21 deterministic samples. The p99 is the slowest of 21 runs, a local tail estimate rather than a production SLO percentile. Treat the result as a measurement for the current machine and build configuration, not as a universal performance claim.

## Use as a CMake dependency

Add CLOB as a subdirectory:

```cmake
add_subdirectory(path/to/clob)
target_link_libraries(your_target PRIVATE clob::clob)
```

The `clob` target exports `include/clob.hpp` and requires C++17.

To install it:

```sh
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/path/to/prefix
cmake --build build --config Release
cmake --install build
```

Then consume the installed package:

```cmake
find_package(clob 0.1 CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE clob::clob)
```

CI also installs the package into a clean prefix and builds a separate consumer project against it.

## Threading and boundaries

A `Book` is single-threaded. Synchronize access externally before sharing it across threads. Copying is disabled because the order index stores list iterators. Move construction and move assignment transfer the complete book and leave the source empty.

CLOB is the in-memory matching-book layer. It does not implement networking, account balances, persistence, self-trade prevention, stop or iceberg orders, or order modification.

## License

AGPL-3.0-only. See [LICENSE](LICENSE). Commercial licensing is available under a separate signed agreement; see [COMMERCIAL.md](COMMERCIAL.md).
