#include "clob.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <tuple>
#include <vector>

static int checks;

static void check(bool ok, const char* msg) {
    if (!ok) {
        std::cerr << "FAIL " << msg << "\n";
        std::exit(1);
    }
    ++checks;
}

template <typename F>
static void fails(const char* msg, F&& fn) {
    try {
        fn();
    } catch (const clob::Error&) {
        ++checks;
        return;
    }
    std::cerr << "FAIL expected " << msg << "\n";
    std::exit(1);
}

static void eq_trades(const std::vector<clob::Trade>& got, const std::vector<clob::Trade>& want,
                      const char* msg) {
    if (got != want) {
        std::cerr << "FAIL " << msg << " trades " << got.size() << " vs " << want.size() << "\n";
        std::exit(1);
    }
    ++checks;
}

int main() {
    using clob::Side;
    clob::Book book;
    check(!book.best_bid() && !book.best_ask(), "empty top");
    check(book.market(1, Side::Buy, 5).empty(), "empty market");
    check(!book.contains(1), "market did not rest");

    eq_trades(book.limit(1, Side::Buy, 100, 5), {}, "rest bid");
    check(book.best_bid() == 100 && book.qty_at(Side::Buy, 100) == 5, "bid 100");
    check(book.resting() == 1, "one resting");

    eq_trades(book.limit(2, Side::Buy, 101, 1), {}, "better bid");
    check(book.best_bid() == 101, "best is 101");

    eq_trades(book.market(9, Side::Sell, 2),
              {{9, 2, 101, 1}, {9, 1, 100, 1}}, "price priority");
    check(book.best_bid() == 100 && book.qty_at(Side::Buy, 100) == 4, "residual bid");
    check(!book.contains(2) && book.contains(1), "maker gone");

    clob::Book ladder;
    eq_trades(ladder.limit(3, Side::Sell, 100, 5), {}, "ask 100");
    eq_trades(ladder.limit(4, Side::Sell, 101, 5), {}, "ask 101");
    check(ladder.best_ask() == 100, "best ask");
    eq_trades(ladder.market(10, Side::Buy, 8),
              {{10, 3, 100, 5}, {10, 4, 101, 3}}, "sweep two asks");
    check(ladder.qty_at(Side::Sell, 101) == 2 && !ladder.contains(3), "ask residual");
    check(!ladder.contains(10), "taker not resting");

    eq_trades(ladder.limit(5, Side::Buy, 99, 4), {}, "no cross");
    check(ladder.best_bid() == 99 && ladder.best_ask() == 101, "no cross top");
    eq_trades(ladder.limit(6, Side::Buy, 101, 2), {{6, 4, 101, 2}}, "lift the ask");
    check(!ladder.best_ask() && !ladder.contains(4) && !ladder.contains(6), "ask cleared");
    check(ladder.contains(5) && ladder.qty_at(Side::Buy, 99) == 4, "bid stayed");

    clob::Book fifo;
    fifo.limit(1, Side::Buy, 50, 5);
    fifo.limit(2, Side::Buy, 50, 5);
    fifo.limit(3, Side::Buy, 50, 5);
    eq_trades(fifo.limit(4, Side::Sell, 50, 3), {{4, 1, 50, 3}}, "fifo front");
    check(fifo.qty_at(Side::Buy, 50) == 12, "fifo qty");
    check(fifo.cancel(1), "cancel front");
    check(!fifo.cancel(1), "cancel missing");
    eq_trades(fifo.limit(5, Side::Sell, 50, 6), {{5, 2, 50, 5}, {5, 3, 50, 1}}, "next in line");
    check(fifo.qty_at(Side::Buy, 50) == 4 && fifo.contains(3), "tail remains");

    clob::Book sweep;
    sweep.limit(1, Side::Sell, 10, 2);
    sweep.limit(2, Side::Sell, 11, 2);
    eq_trades(sweep.limit(3, Side::Buy, 12, 5),
              {{3, 1, 10, 2}, {3, 2, 11, 2}}, "limit sweeps and rests");
    check(sweep.contains(3) && sweep.best_bid() == 12 && sweep.qty_at(Side::Buy, 12) == 1, "remainder");
    check(sweep.levels(Side::Buy).size() == 1 && sweep.levels(Side::Buy)[0].price == 12, "levels");

    clob::Book tif;
    tif.limit(1, Side::Sell, 100, 2);
    tif.limit(2, Side::Sell, 101, 1);
    eq_trades(tif.limit(3, Side::Buy, 101, 4, clob::TimeInForce::Fok), {},
              "FOK rejects insufficient displayed liquidity");
    check(tif.resting() == 2 && tif.qty_at(Side::Sell, 100) == 2
              && tif.qty_at(Side::Sell, 101) == 1,
          "rejected FOK leaves the complete book unchanged");
    eq_trades(tif.limit(4, Side::Buy, 101, 3, clob::TimeInForce::Fok),
              {{4, 1, 100, 2}, {4, 2, 101, 1}}, "FOK executes across price levels");
    check(tif.resting() == 0 && !tif.contains(4), "filled FOK never rests");

    clob::Book reports;
    reports.limit(100, Side::Sell, 100, 2);
    auto resting_report = reports.limit_report(101, Side::Buy, 100, 5);
    check(resting_report.order_id == 101 && resting_report.requested_qty == 5,
          "report preserves order identity and requested quantity");
    check(resting_report.executed_qty == 2 && resting_report.remaining_qty == 3,
          "GTC report exposes partial execution and remainder");
    check(resting_report.resting && resting_report.status == clob::ExecutionStatus::Resting,
          "GTC report identifies resting remainder");
    check(reports.contains(101) && reports.qty_at(Side::Buy, 100) == 3,
          "GTC report matches book state");

    clob::Book ioc_reports;
    ioc_reports.limit(110, Side::Sell, 100, 2);
    auto ioc_report = ioc_reports.limit_report(111, Side::Buy, 100, 5, clob::TimeInForce::Ioc);
    check(ioc_report.executed_qty == 2 && ioc_report.remaining_qty == 3,
          "IOC report exposes cancelled remainder");
    check(!ioc_report.resting &&
              ioc_report.status == clob::ExecutionStatus::CancelledRemainder,
          "IOC report identifies cancelled remainder");

    clob::Book fok_reports;
    fok_reports.limit(120, Side::Sell, 100, 2);
    auto fok_report = fok_reports.limit_report(121, Side::Buy, 100, 3, clob::TimeInForce::Fok);
    check(fok_report.executed_qty == 0 && fok_report.remaining_qty == 3,
          "rejected FOK report exposes unfilled quantity");
    check(!fok_report.resting && fok_report.status == clob::ExecutionStatus::Unfilled,
          "rejected FOK report identifies unfilled status");
    check(fok_reports.resting() == 1 && fok_reports.qty_at(Side::Sell, 100) == 2,
          "rejected FOK report leaves book unchanged");

    clob::Book market_reports;
    market_reports.limit(130, Side::Sell, 100, 2);
    auto market_report = market_reports.market_report(131, Side::Buy, 5);
    check(market_report.executed_qty == 2 && market_report.remaining_qty == 3,
          "market report exposes partial fill");
    check(!market_report.resting &&
              market_report.status == clob::ExecutionStatus::CancelledRemainder,
          "market report identifies non-resting remainder");
    auto empty_market_report = market_reports.market_report(132, Side::Buy, 1);
    check(empty_market_report.executed_qty == 0 && empty_market_report.remaining_qty == 1 &&
              empty_market_report.status == clob::ExecutionStatus::Unfilled,
          "empty market report identifies unfilled quantity");

    clob::Book ioc;
    ioc.limit(1, Side::Sell, 100, 2);
    eq_trades(ioc.limit(2, Side::Buy, 100, 5, clob::TimeInForce::Ioc),
              {{2, 1, 100, 2}}, "IOC executes available quantity");
    check(ioc.resting() == 0 && !ioc.contains(2) && !ioc.best_ask() && !ioc.best_bid(),
          "IOC discards unfilled remainder");
    eq_trades(ioc.limit(3, Side::Buy, 90, 5, clob::TimeInForce::Ioc), {},
              "non-crossing IOC returns no trades");
    check(ioc.resting() == 0 && !ioc.contains(3), "non-crossing IOC never rests");
    fails("invalid time in force", [&] {
        ioc.limit(4, Side::Buy, 90, 1, static_cast<clob::TimeInForce>(99));
    });

    clob::Book cross;
    cross.limit(1, Side::Buy, 100, 3);
    eq_trades(cross.limit(2, Side::Sell, 101, 3), {}, "sell above bid");
    check(cross.best_ask() == 101 && cross.best_bid() == 100, "uncrossed");
    eq_trades(cross.limit(3, Side::Sell, 100, 1), {{3, 1, 100, 1}}, "sell hits bid");

    fails("invalid side", [&] { cross.limit(9, static_cast<Side>(99), 1, 1); });
    fails("invalid market side", [&] { cross.market(9, static_cast<Side>(99), 1); });
    fails("invalid query side", [&] { cross.qty_at(static_cast<Side>(99), 1); });
    fails("qty", [&] { cross.limit(9, Side::Buy, 1, 0); });
    fails("neg qty", [&] { cross.market(9, Side::Buy, -1); });
    fails("price", [&] { cross.limit(9, Side::Buy, 0, 1); });
    fails("dup", [&] { cross.limit(1, Side::Sell, 50, 1); });
    check(cross.contains(1), "dup did not remove");

    clob::Book bounded;
    bounded.limit(1, Side::Buy, 10, std::numeric_limits<int64_t>::max());
    fails("aggregate level quantity overflow", [&] {
        bounded.limit(2, Side::Buy, 10, 1);
    });
    check(bounded.contains(1) && !bounded.contains(2), "overflow insertion rolls back");
    check(bounded.qty_at(Side::Buy, 10) == std::numeric_limits<int64_t>::max(),
          "overflow leaves existing level unchanged");


    // Batch cancellation spans both sides and price levels. Duplicate and
    // unknown IDs are harmless, and every aggregate remains exact.
    clob::Book batch_cancel;
    batch_cancel.limit(201, Side::Buy, 99, 4);
    batch_cancel.limit(202, Side::Buy, 98, 7);
    batch_cancel.limit(203, Side::Sell, 101, 5);
    batch_cancel.limit(204, Side::Sell, 102, 6);
    batch_cancel.limit(205, Side::Buy, 99, 3);
    const std::size_t batch_removed =
        batch_cancel.cancel_many({201, 203, 999, 201, 204});
    check(batch_removed == 3, "batch cancellation counts distinct live orders");
    check(!batch_cancel.contains(201) && !batch_cancel.contains(203)
              && !batch_cancel.contains(204), "batch cancellation removes requested orders");
    check(batch_cancel.contains(202) && batch_cancel.contains(205),
          "batch cancellation preserves unrequested orders");
    check(batch_cancel.qty_at(Side::Buy, 99) == 3
              && batch_cancel.qty_at(Side::Buy, 98) == 7,
          "batch cancellation preserves bid aggregates");
    check(batch_cancel.qty_at(Side::Sell, 101) == 0
              && batch_cancel.qty_at(Side::Sell, 102) == 0,
          "batch cancellation removes empty ask levels");
    check(batch_cancel.best_bid() == 99 && !batch_cancel.best_ask()
              && batch_cancel.resting() == 2,
          "batch cancellation refreshes book top and resting count");
    check(batch_cancel.cancel_many({999, 201, 203}) == 0,
          "batch cancellation ignores only missing IDs");

    // Large single-level queues exercise aggregate maintenance through
    // insertion, arbitrary cancellation, partial FIFO fills and full sweeps.
    clob::Book deep;
    for (uint64_t id = 1; id <= 4096; ++id) {
        deep.limit(id, Side::Buy, 500, 1);
        deep.limit(id + 10000, Side::Sell, 700, 1);
    }
    check(deep.qty_at(Side::Buy, 500) == 4096, "large bid aggregate after insert");
    check(deep.qty_at(Side::Sell, 700) == 4096, "large ask aggregate after insert");
    for (uint64_t id = 2; id <= 4096; id += 2) {
        check(deep.cancel(id), "cancel from large bid queue");
        check(deep.cancel(id + 10000), "cancel from large ask queue");
    }
    check(deep.qty_at(Side::Buy, 500) == 2048, "large bid aggregate after cancel");
    check(deep.qty_at(Side::Sell, 700) == 2048, "large ask aggregate after cancel");
    auto bid_sweep = deep.market(30001, Side::Sell, 1024);
    auto ask_sweep = deep.market(30002, Side::Buy, 1024);
    check(bid_sweep.size() == 1024, "large bid FIFO sweep fill count");
    check(ask_sweep.size() == 1024, "large ask FIFO sweep fill count");
    check(deep.qty_at(Side::Buy, 500) == 1024, "large bid aggregate after partial sweep");
    check(deep.qty_at(Side::Sell, 700) == 1024, "large ask aggregate after partial sweep");
    check(deep.resting() == 2048, "large two-sided book resting count");

    clob::Book full_level_match;
    full_level_match.limit(1, Side::Buy, 10, std::numeric_limits<int64_t>::max());
    eq_trades(full_level_match.limit(2, Side::Sell, 10, 1),
              {{2, 1, 10, 1}}, "fully matched limit does not reserve resting capacity");
    check(!full_level_match.contains(2) && full_level_match.qty_at(Side::Buy, 10)
              == std::numeric_limits<int64_t>::max() - 1,
          "fully matched limit leaves no staged remainder");

    clob::Book moved = std::move(cross);
    check(moved.contains(1) && moved.cancel(1), "move keeps queue");
    check(!moved.contains(1), "cancelled after move");
    check(cross.resting() == 0 && !cross.best_bid() && !cross.best_ask(),
          "move construction empties source");

    clob::Book move_source;
    move_source.limit(20, Side::Sell, 250, 7);
    clob::Book move_target;
    move_target.limit(21, Side::Buy, 200, 3);
    move_target = std::move(move_source);
    check(move_target.contains(20) && !move_target.contains(21),
          "move assignment replaces destination");
    check(move_source.resting() == 0 && !move_source.best_bid() && !move_source.best_ask(),
          "move assignment empties source");

    eq_trades(move_target.limit(22, Side::Buy, 250, 3),
              {{22, 20, 250, 3}}, "moved index survives matching");
    check(move_target.contains(20) && move_target.qty_at(Side::Sell, 250) == 4,
          "moved maker remainder and aggregate");
    check(move_target.cancel(20) && move_target.resting() == 0,
          "moved index survives cancellation");

    // Brute-force book. Same price-time rules, vector instead of a ladder.
    struct Rest {
        uint64_t id;
        Side side;
        int64_t price;
        int64_t qty;
        int seq;
    };
    std::vector<Rest> live;
    int seq = 0;
    clob::Book fuzz;
    auto same = [&] {
        std::vector<std::tuple<uint64_t, int, int64_t, int64_t>> a, b;
        for (const auto& r : live) {
            if (r.qty > 0) {
                a.emplace_back(r.id, r.side == Side::Buy ? 0 : 1, r.price, r.qty);
            }
        }
        // Reconstruct from the real book via cancel-free observation: levels + contains
        // is not a full order list. Compare aggregates and walk ids we still track.
        std::sort(a.begin(), a.end());
        for (const auto& r : live) {
            if (r.qty <= 0) {
                continue;
            }
            if (!fuzz.contains(r.id) || fuzz.qty_at(r.side, r.price) <= 0) {
                std::cerr << "FAIL shadow id " << r.id << "\n";
                std::exit(1);
            }
            b.emplace_back(r.id, r.side == Side::Buy ? 0 : 1, r.price, r.qty);
        }
        std::sort(b.begin(), b.end());
        check(a == b, "shadow ids");
        check(fuzz.resting() == a.size(), "shadow count");
        auto bb = fuzz.best_bid();
        auto ba = fuzz.best_ask();
        std::optional<int64_t> ebb, eba;
        for (const auto& r : live) {
            if (r.qty <= 0) {
                continue;
            }
            if (r.side == Side::Buy && (!ebb || r.price > *ebb)) {
                ebb = r.price;
            }
            if (r.side == Side::Sell && (!eba || r.price < *eba)) {
                eba = r.price;
            }
        }
        check(bb == ebb && ba == eba, "shadow top");
        for (int px = 1; px <= 12; ++px) {
            int64_t qb = 0, qa = 0;
            for (const auto& r : live) {
                if (r.qty <= 0 || r.price != px) {
                    continue;
                }
                if (r.side == Side::Buy) {
                    qb += r.qty;
                } else {
                    qa += r.qty;
                }
            }
            check(fuzz.qty_at(Side::Buy, px) == qb && fuzz.qty_at(Side::Sell, px) == qa, "shadow qty");
        }
    };
    auto apply = [&](uint64_t id, Side side, const int64_t* limit, int64_t qty) {
        std::vector<int> idx;
        for (int i = 0; i < static_cast<int>(live.size()); ++i) {
            if (live[i].qty <= 0 || live[i].side == side) {
                continue;
            }
            if (limit != nullptr) {
                if (side == Side::Buy && live[i].price > *limit) {
                    continue;
                }
                if (side == Side::Sell && live[i].price < *limit) {
                    continue;
                }
            }
            idx.push_back(i);
        }
        std::sort(idx.begin(), idx.end(), [&](int a, int c) {
            if (live[a].price != live[c].price) {
                if (side == Side::Buy) {
                    return live[a].price < live[c].price;
                }
                return live[a].price > live[c].price;
            }
            return live[a].seq < live[c].seq;
        });
        std::vector<clob::Trade> trades;
        for (int i : idx) {
            if (qty == 0 || live[i].qty == 0) {
                continue;
            }
            int64_t fill = live[i].qty < qty ? live[i].qty : qty;
            trades.push_back(clob::Trade{id, live[i].id, live[i].price, fill});
            qty -= fill;
            live[i].qty -= fill;
        }
        if (limit != nullptr && qty > 0) {
            live.push_back(Rest{id, side, *limit, qty, seq++});
        }
        return trades;
    };

    std::mt19937 rng(20261119);
    std::uniform_int_distribution<int> kind(0, 9);
    std::uniform_int_distribution<int> price(1, 12);
    std::uniform_int_distribution<int> qty(1, 6);
    std::uniform_int_distribution<int> ident(1, 40);
    std::uniform_int_distribution<int> coin(0, 1);
    for (int step = 0; step < 2000; ++step) {
        int id = ident(rng);
        Side side = coin(rng) == 0 ? Side::Buy : Side::Sell;
        bool exists = false;
        for (const auto& r : live) {
            if (r.id == static_cast<uint64_t>(id) && r.qty > 0) {
                exists = true;
            }
        }
        int k = kind(rng);
        if (k < 6) {
            int64_t px = price(rng);
            int64_t q = qty(rng);
            if (exists) {
                fails("fuzz dup", [&] { fuzz.limit(static_cast<uint64_t>(id), side, px, q); });
            } else {
                auto got = fuzz.limit(static_cast<uint64_t>(id), side, px, q);
                auto want = apply(static_cast<uint64_t>(id), side, &px, q);
                if (got != want) {
                    std::cerr << "FAIL fuzz limit step " << step << "\n";
                    std::exit(1);
                }
                ++checks;
            }
        } else if (k < 8) {
            int64_t q = qty(rng);
            if (exists) {
                fails("fuzz mdup", [&] { fuzz.market(static_cast<uint64_t>(id), side, q); });
            } else {
                auto got = fuzz.market(static_cast<uint64_t>(id), side, q);
                auto want = apply(static_cast<uint64_t>(id), side, nullptr, q);
                if (got != want) {
                    std::cerr << "FAIL fuzz market step " << step << "\n";
                    std::exit(1);
                }
                ++checks;
            }
        } else {
            bool ok = fuzz.cancel(static_cast<uint64_t>(id));
            bool want = false;
            for (auto& r : live) {
                if (r.id == static_cast<uint64_t>(id) && r.qty > 0) {
                    r.qty = 0;
                    want = true;
                }
            }
            check(ok == want, "fuzz cancel");
        }
        same();
    }

    // High-volume same-price queue: preserve FIFO across bulk cancellation
    // and partial market execution without corrupting aggregate level quantity.
    {
        clob::Book stress;
        constexpr uint64_t count = 20000;
        for (uint64_t id = 1; id <= count; ++id) {
            auto trades = stress.limit(id, Side::Buy, 100, 3);
            check(trades.empty(), "stress resting insert");
        }
        check(stress.resting() == count, "stress resting count");
        check(stress.qty_at(Side::Buy, 100) == static_cast<int64_t>(count * 3),
              "stress aggregate before cancels");
        for (uint64_t id = 2; id <= count; id += 2) {
            check(stress.cancel(id), "stress alternating cancel");
        }
        check(stress.resting() == count / 2, "stress count after cancels");
        check(stress.qty_at(Side::Buy, 100) == static_cast<int64_t>(count / 2 * 3),
              "stress aggregate after cancels");

        auto fills = stress.market(count + 1, Side::Sell, 15000);
        check(fills.size() == 5000, "stress partial fill count");
        check(fills.front().maker == 1 && fills.front().qty == 3,
              "stress FIFO first maker");
        check(fills.back().maker == 9999 && fills.back().qty == 3,
              "stress FIFO final maker");
        check(stress.resting() == 5000, "stress remaining resting count");
        check(stress.qty_at(Side::Buy, 100) == 15000,
              "stress aggregate after partial market");
    }

    std::cout << "clob: " << checks << " checks passed\n";
    return 0;
}
