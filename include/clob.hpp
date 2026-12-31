#pragma once

#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace clob {

enum class Side { Buy, Sell };
enum class TimeInForce { Gtc, Ioc, Fok };
enum class ExecutionStatus { Filled, Resting, CancelledRemainder, Unfilled };

struct Trade {
    uint64_t taker;
    uint64_t maker;
    int64_t price;
    int64_t qty;
    bool operator==(const Trade& o) const {
        return taker == o.taker && maker == o.maker && price == o.price && qty == o.qty;
    }
};

struct ExecutionReport {
    uint64_t order_id;
    int64_t requested_qty;
    int64_t executed_qty;
    int64_t remaining_qty;
    bool resting;
    ExecutionStatus status;
    std::vector<Trade> trades;
};

struct Level {
    int64_t price;
    int64_t qty;
    bool operator==(const Level& o) const { return price == o.price && qty == o.qty; }
};

class Error : public std::invalid_argument {
public:
    explicit Error(const std::string& m) : std::invalid_argument(m) {}
};

// Price-time priority. Prices are positive integer ticks.
// The trade price is the resting order's price. A market order does not rest.
// One thread. No network.
class Book {
public:
    Book() = default;
    Book(const Book&) = delete;
    Book& operator=(const Book&) = delete;
    Book(Book&& other) noexcept
        : bids_(std::move(other.bids_)),
          asks_(std::move(other.asks_)),
          index_(std::move(other.index_)) {
        other.index_.clear();
        other.bids_.clear();
        other.asks_.clear();
    }

    Book& operator=(Book&& other) noexcept {
        if (this != &other) {
            index_.clear();
            bids_ = std::move(other.bids_);
            asks_ = std::move(other.asks_);
            index_ = std::move(other.index_);
            other.index_.clear();
            other.bids_.clear();
            other.asks_.clear();
        }
        return *this;
    }

    std::vector<Trade> limit(uint64_t id, Side side, int64_t price, int64_t qty,
                              TimeInForce tif = TimeInForce::Gtc);
    std::vector<Trade> market(uint64_t id, Side side, int64_t qty);
    ExecutionReport limit_report(uint64_t id, Side side, int64_t price, int64_t qty,
                                 TimeInForce tif = TimeInForce::Gtc);
    ExecutionReport market_report(uint64_t id, Side side, int64_t qty);
    bool cancel(uint64_t id);
    // Cancels each distinct resting order ID at most once; unknown IDs are ignored.
    std::size_t cancel_many(const std::vector<uint64_t>& ids);

    std::optional<int64_t> best_bid() const;
    std::optional<int64_t> best_ask() const;
    int64_t qty_at(Side side, int64_t price) const;
    std::vector<Level> levels(Side side) const;
    bool contains(uint64_t id) const;
    std::size_t resting() const;

private:
    struct Order {
        uint64_t id;
        int64_t qty;
    };
    struct PriceLevel {
        std::list<Order> orders;
        int64_t total_qty = 0;
    };
    struct Loc {
        Side side;
        int64_t price;
        std::list<Order>::iterator it;
    };

    void hit(uint64_t taker, Side side, const int64_t* limit, int64_t& qty, std::vector<Trade>& trades);
    void rest(uint64_t id, Side side, int64_t price, int64_t qty);
    void require_fresh(uint64_t id) const;
    static void require_qty(int64_t qty);
    static void require_side(Side side);
    static void require_tif(TimeInForce tif);

    std::map<int64_t, PriceLevel, std::greater<int64_t>> bids_;
    std::map<int64_t, PriceLevel> asks_;
    std::unordered_map<uint64_t, Loc> index_;
};

}  // namespace clob
