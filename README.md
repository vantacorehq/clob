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
- A GTC limit remainder joins the back of its price-level queue.
- IOC executes immediately and discards any unfilled remainder.
- FOK executes only when the entire quantity is immediately available within the limit; otherwise it returns no trades and leaves the book unchanged.
- Cancel removes one resting order id. Unknown ids return `false`.
- Two orders cannot rest with the same id. An id becomes reusable after full fill or cancellation.
- `levels` reports each side from best price to worst price. Aggregate level quantity is maintained on every insert, fill and cancel, so `qty_at` is constant-time.
- Matching plans the exact maker-fill count and reserves trade storage before mutating the book; FOK rejection is mutation-free.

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

A `Book` is single-threaded and must be externally synchronized before sharing between threads. Copying is disabled because the queue index stores list iterators. Move construction and move assignment transfer the complete book and leave the source empty.

This repository implements the matching book only. It does not provide networking, accounts, self-trade prevention, stop orders, iceberg orders, or order modification.

## License

See [LICENSE](LICENSE).
