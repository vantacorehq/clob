<p align="center">
  <img src="banner.svg" alt="CLOB — price-time priority limit order book" width="100%">
</p>

# CLOB

**A deterministic limit order book with price-time priority and integer ticks.**

CLOB is a C++17 matching core. It models resting bid and ask queues, executes crossing orders at the resting order's price, and preserves FIFO order within each price level. Prices and quantities are positive `int64` values; floating-point prices are not used.

## Matching semantics

- A buy limit matches asks priced at or below its limit, lowest ask first.
- A sell limit matches bids priced at or above its limit, highest bid first.
- A trade executes at the resting maker order's price.
- A market order never rests.
- An unfilled remainder of a limit order joins the back of its price-level queue.
- Cancel removes one resting order id. Unknown ids return `false`.
- Two orders cannot rest with the same id. An id becomes reusable after full fill or cancellation.
- `levels` reports each side from best price to worst price.

## Example

```cpp
clob::Book book;

book.limit(1, clob::Side::Sell, 100, 5);
auto trades = book.limit(2, clob::Side::Buy, 100, 2);

// One execution:
// taker=2, maker=1, price=100, quantity=2
```

The resting sell is the maker, so the execution price is 100. The remaining quantity on order 1 stays in its queue.

## Build and test

```bash
make test
```

The project targets C++17.

## Concurrency and scope

A `Book` is single-threaded and must be externally synchronized before sharing between threads. Copying is disabled because the queue is an intrusive index of list iterators; move leaves the source empty.

This repository implements the matching book only. It does not provide networking, accounts, self-trade prevention, stop orders, iceberg orders, or order modification.

## License

See [LICENSE](LICENSE).
