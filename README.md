# CLOB

> **Run:** `make test && make bench`
> **Benchmark:** `make bench` — 3 warmups and 21 measured runs of 250,000 maker/taker pairs each; reports p50/p95 throughput and a stable workload checksum.
> **Performance figures:** emitted by the benchmark for the current compiler and host. No universal ops/s claim is published; compare results only with the recorded machine and build configuration.

> **Run:** `make test && make bench`
> **Benchmark:** `make bench` — deterministic maker/taker workload; prints measured throughput and workload checksum.
> **Performance figures:** machine-specific output from the command above. No fixed ops/s figure is published here because the repository's README does not contain a verified run artifact.

<p align="center">
  <img src="docs/architecture.svg" alt="Price-time order book" width="100%">
</p>
A deterministic C++17 limit order book with price-time priority and integer ticks.

CLOB maintains resting bid and ask queues, matches crossing orders at the resting maker's price, and preserves FIFO order within each price level. Prices and quantities are positive `int64` values; floating-point prices are not used.

## Matching rules

- A buy limit matches asks at or below its limit, lowest ask first.
- A sell limit matches bids at or above its limit, highest bid first.
- Executions use the resting maker order's price.
- Market orders never rest.
- A GTC limit remainder joins the back of its price-level queue.
- IOC executes immediately and discards any unfilled remainder.
- FOK executes only when the full quantity is immediately available within the limit; otherwise it returns no trades and leaves the book unchanged.
- Cancellation removes one resting order id. Unknown ids return `false`.
- Resting order ids are unique. An id becomes reusable after full fill or cancellation.
- `levels` reports each side from best price to worst price. Aggregate level quantity is maintained on insert, fill, and cancel, so `qty_at` is constant-time.

Matching plans the exact maker-fill count and reserves trade storage before mutating the book. FOK rejection is mutation-free.

## Example

```cpp
#include "clob.hpp"

clob::Book book;

book.limit(1, clob::Side::Sell, 100, 5);
auto trades = book.limit(2, clob::Side::Buy, 100, 2);

// One execution: taker=2, maker=1, price=100, quantity=2.
```

The resting sell is the maker. Its remaining quantity stays in its price-level queue.

## Execution reports

`limit_report` and `market_report` return an `ExecutionReport` alongside the individual trades. The report includes the order id, requested quantity, executed quantity, unfilled quantity, whether a remainder is resting, and an `ExecutionStatus` (`Filled`, `Resting`, `CancelledRemainder`, or `Unfilled`). This makes IOC remainder cancellation and FOK rejection explicit without changing the existing `limit` and `market` trade-vector APIs.

```cpp
auto report = book.limit_report(2, clob::Side::Buy, 100, 5, clob::TimeInForce::Ioc);
if (report.status == clob::ExecutionStatus::CancelledRemainder) {
    // report.executed_qty is filled; report.remaining_qty was not rested.
}
```

## Build and test

```bash
make test
make bench
```

The project targets C++17. The benchmark runs a deterministic maker/taker workload, validates every execution report, and prints measured throughput with a workload checksum.


## CMake integration

Use CLOB as a library from an existing CMake project:

```cmake
add_subdirectory(path/to/clob)
target_link_libraries(your_target PRIVATE clob::clob)
```

The `clob` target exports `include/clob.hpp` and requires C++17. A normal CMake build also creates `clob_tests` and `clob_bench`; run tests with `ctest --test-dir build --output-on-failure`. Set `-DCLOB_BUILD_BENCHMARKS=OFF` to omit the benchmark executable.

To install the library and consume it from another CMake project:

```sh
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/path/to/prefix
cmake --build build --config Release
cmake --install build
```

The installed package provides `clob::clob`:

```cmake
find_package(clob 0.1 CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE clob::clob)
```

CI installs the package into a clean prefix and builds a separate consumer project against it.

## Concurrency and scope

A `Book` is single-threaded and must be externally synchronized before sharing between threads. Copying is disabled because the queue index stores list iterators. Move construction and move assignment transfer the complete book and leave the source empty.

This repository implements the matching book only. It does not provide networking, accounts, self-trade prevention, stop orders, iceberg orders, or order modification.

## License

See [LICENSE](LICENSE).
