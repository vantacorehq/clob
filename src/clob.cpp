#include "clob.hpp"

#include <algorithm>
#include <iterator>
#include <limits>

namespace clob {

void Book::require_qty(int64_t qty) {
    if (qty <= 0) {
        throw Error("qty");
    }
}

void Book::require_side(Side side) {
    if (side != Side::Buy && side != Side::Sell) {
        throw Error("side");
    }
}

void Book::require_tif(TimeInForce tif) {
    if (tif != TimeInForce::Gtc && tif != TimeInForce::Ioc && tif != TimeInForce::Fok) {
        throw Error("time in force");
    }
}

void Book::require_fresh(uint64_t id) const {
    if (index_.find(id) != index_.end()) {
        throw Error("duplicate id");
    }
}

void Book::hit(uint64_t taker, Side side, const int64_t* limit, int64_t& qty,
               std::vector<Trade>& trades) {
    if (side == Side::Buy) {
        while (qty > 0 && !asks_.empty()) {
            auto lvl = asks_.begin();
            if (limit != nullptr && lvl->first > *limit) {
                break;
            }
            auto& level = lvl->second;
            auto& front = level.orders.front();
            int64_t fill = front.qty < qty ? front.qty : qty;
            uint64_t maker = front.id;
            trades.push_back(Trade{taker, maker, lvl->first, fill});
            qty -= fill;
            front.qty -= fill;
            level.total_qty -= fill;
            if (front.qty == 0) {
                index_.erase(maker);
                level.orders.pop_front();
                if (level.orders.empty()) {
                    asks_.erase(lvl);
                }
            }
        }
    } else {
        while (qty > 0 && !bids_.empty()) {
            auto lvl = bids_.begin();
            if (limit != nullptr && lvl->first < *limit) {
                break;
            }
            auto& level = lvl->second;
            auto& front = level.orders.front();
            int64_t fill = front.qty < qty ? front.qty : qty;
            uint64_t maker = front.id;
            trades.push_back(Trade{taker, maker, lvl->first, fill});
            qty -= fill;
            front.qty -= fill;
            level.total_qty -= fill;
            if (front.qty == 0) {
                index_.erase(maker);
                level.orders.pop_front();
                if (level.orders.empty()) {
                    bids_.erase(lvl);
                }
            }
        }
    }
}

void Book::rest(uint64_t id, Side side, int64_t price, int64_t qty) {
    auto insert = [&](auto& levels) {
        auto [level_it, created] = levels.try_emplace(price);
        auto& level = level_it->second;
        if (qty > std::numeric_limits<int64_t>::max() - level.total_qty) {
            if (created) levels.erase(level_it);
            throw Error("qty");
        }

        try {
            level.orders.push_back(Order{id, qty});
        } catch (...) {
            if (created) levels.erase(level_it);
            throw;
        }

        auto order_it = std::prev(level.orders.end());
        try {
            auto [index_it, inserted] = index_.emplace(id, Loc{side, price, order_it});
            (void)index_it;
            if (!inserted) throw Error("duplicate id");
        } catch (...) {
            level.orders.erase(order_it);
            if (level.orders.empty()) levels.erase(level_it);
            throw;
        }
        level.total_qty += qty;
    };

    if (side == Side::Buy) {
        insert(bids_);
    } else {
        insert(asks_);
    }
}

std::vector<Trade> Book::limit(uint64_t id, Side side, int64_t price, int64_t qty,
                                  TimeInForce tif) {
    return limit_report(id, side, price, qty, tif).trades;
}

ExecutionReport Book::limit_report(uint64_t id, Side side, int64_t price, int64_t qty,
                                   TimeInForce tif) {
    require_side(side);
    require_tif(tif);
    require_qty(qty);
    if (price <= 0) {
        throw Error("price");
    }
    require_fresh(id);
    const int64_t requested = qty;

    // Plan the exact execution before mutation. Reserving exactly the number
    // of maker fills keeps allocation out of the mutation phase and avoids
    // reserving one Trade for every unrelated resting order in the book.
    int64_t staged_qty = qty;
    std::size_t trade_count = 0;
    if (side == Side::Buy) {
        for (const auto& [ask, level] : asks_) {
            if (ask > price || staged_qty == 0) break;
            if (staged_qty >= level.total_qty) {
                staged_qty -= level.total_qty;
                trade_count += level.orders.size();
                continue;
            }
            for (const auto& order : level.orders) {
                ++trade_count;
                staged_qty -= std::min(order.qty, staged_qty);
                if (staged_qty == 0) break;
            }
        }
    } else {
        for (const auto& [bid, level] : bids_) {
            if (bid < price || staged_qty == 0) break;
            if (staged_qty >= level.total_qty) {
                staged_qty -= level.total_qty;
                trade_count += level.orders.size();
                continue;
            }
            for (const auto& order : level.orders) {
                ++trade_count;
                staged_qty -= std::min(order.qty, staged_qty);
                if (staged_qty == 0) break;
            }
        }
    }

    // FOK is all-or-nothing: an insufficient book is left untouched.
    if (tif == TimeInForce::Fok && staged_qty > 0) {
        return ExecutionReport{id, requested, 0, requested, false, ExecutionStatus::Unfilled, {}};
    }

    // GTC stages its remainder before matching so no allocation is needed
    // after maker state starts changing. IOC deliberately discards it.
    const bool rests_remainder = tif == TimeInForce::Gtc && staged_qty > 0;
    std::vector<Trade> trades;
    trades.reserve(trade_count);
    if (rests_remainder) {
        rest(id, side, price, staged_qty);
    }
    hit(id, side, &price, qty, trades);
    if (rests_remainder) {
        auto staged = index_.find(id);
        staged->second.it->qty = qty;
    }
    const int64_t executed = requested - qty;
    const ExecutionStatus status =
        qty == 0 ? ExecutionStatus::Filled
                 : (rests_remainder ? ExecutionStatus::Resting
                                    : (executed > 0 ? ExecutionStatus::CancelledRemainder
                                                    : ExecutionStatus::Unfilled));
    return ExecutionReport{id, requested, executed, qty, rests_remainder, status, std::move(trades)};
}

std::vector<Trade> Book::market(uint64_t id, Side side, int64_t qty) {
    return market_report(id, side, qty).trades;
}

ExecutionReport Book::market_report(uint64_t id, Side side, int64_t qty) {
    require_side(side);
    require_qty(qty);
    require_fresh(id);
    std::size_t trade_count = 0;
    int64_t remaining = qty;
    auto plan_level = [&](const PriceLevel& level) {
        if (remaining == 0) return;
        if (remaining >= level.total_qty) {
            remaining -= level.total_qty;
            trade_count += level.orders.size();
            return;
        }
        for (const auto& order : level.orders) {
            ++trade_count;
            remaining -= std::min(order.qty, remaining);
            if (remaining == 0) break;
        }
    };
    if (side == Side::Buy) {
        for (const auto& [price, level] : asks_) {
            (void)price;
            if (remaining == 0) break;
            plan_level(level);
        }
    } else {
        for (const auto& [price, level] : bids_) {
            (void)price;
            if (remaining == 0) break;
            plan_level(level);
        }
    }
    std::vector<Trade> trades;
    trades.reserve(trade_count);
    const int64_t requested = qty;
    hit(id, side, nullptr, qty, trades);
    const int64_t executed = requested - qty;
    const ExecutionStatus status =
        qty == 0 ? ExecutionStatus::Filled
                 : (executed > 0 ? ExecutionStatus::CancelledRemainder
                                 : ExecutionStatus::Unfilled);
    return ExecutionReport{id, requested, executed, qty, false, status, std::move(trades)};
}

bool Book::cancel(uint64_t id) {
    auto it = index_.find(id);
    if (it == index_.end()) {
        return false;
    }
    Loc loc = it->second;
    index_.erase(it);
    if (loc.side == Side::Buy) {
        auto lvl = bids_.find(loc.price);
        lvl->second.total_qty -= loc.it->qty;
        lvl->second.orders.erase(loc.it);
        if (lvl->second.orders.empty()) {
            bids_.erase(lvl);
        }
    } else {
        auto lvl = asks_.find(loc.price);
        lvl->second.total_qty -= loc.it->qty;
        lvl->second.orders.erase(loc.it);
        if (lvl->second.orders.empty()) {
            asks_.erase(lvl);
        }
    }
    return true;
}


std::size_t Book::cancel_many(const std::vector<uint64_t>& ids) {
    std::size_t cancelled = 0;
    for (const uint64_t id : ids) {
        auto it = index_.find(id);
        if (it == index_.end()) {
            continue;
        }

        const Loc loc = it->second;
        if (loc.side == Side::Buy) {
            auto level = bids_.find(loc.price);
            level->second.total_qty -= loc.it->qty;
            level->second.orders.erase(loc.it);
            if (level->second.orders.empty()) {
                bids_.erase(level);
            }
        } else {
            auto level = asks_.find(loc.price);
            level->second.total_qty -= loc.it->qty;
            level->second.orders.erase(loc.it);
            if (level->second.orders.empty()) {
                asks_.erase(level);
            }
        }
        index_.erase(it);
        ++cancelled;
    }
    return cancelled;
}

std::optional<int64_t> Book::best_bid() const {
    if (bids_.empty()) {
        return std::nullopt;
    }
    return bids_.begin()->first;
}

std::optional<int64_t> Book::best_ask() const {
    if (asks_.empty()) {
        return std::nullopt;
    }
    return asks_.begin()->first;
}

int64_t Book::qty_at(Side side, int64_t price) const {
    require_side(side);
    if (side == Side::Buy) {
        auto it = bids_.find(price);
        if (it == bids_.end()) {
            return 0;
        }
        return it->second.total_qty;
    }
    auto it = asks_.find(price);
    if (it == asks_.end()) {
        return 0;
    }
    return it->second.total_qty;
}

std::vector<Level> Book::levels(Side side) const {
    require_side(side);
    std::vector<Level> out;
    if (side == Side::Buy) {
        for (const auto& kv : bids_) {
            out.push_back(Level{kv.first, kv.second.total_qty});
        }
    } else {
        for (const auto& kv : asks_) {
            out.push_back(Level{kv.first, kv.second.total_qty});
        }
    }
    return out;
}

bool Book::contains(uint64_t id) const { return index_.find(id) != index_.end(); }

std::size_t Book::resting() const { return index_.size(); }

}  // namespace clob
