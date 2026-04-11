#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <optional>
#include <unordered_map>
#include <vector>

#include "trade.hpp"
#include "types.hpp"

namespace engine {

// Price-time-priority limit order book.
// Prices are offset from base_price into a flat array for O(1) access.
// Valid price range: [base_price, base_price + MaxLevels).
template <std::size_t MaxLevels = 10'000>
class OrderBook {
public:
    explicit OrderBook(Price base_price = 0) : base_price_(base_price) {}

    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;
    OrderBook(OrderBook&&) = default;
    OrderBook& operator=(OrderBook&&) = default;

    std::vector<Trade> add_order(const Order& order) {
        if (order.type == OrderType::Cancel) return {};

        if (order.side == Side::Buy) return process_buy(order);
        return process_sell(order);
    }

    bool cancel_order(OrderId id) {
        auto it = order_location_.find(id);
        if (it == order_location_.end()) return false;

        auto& [side, price] = it->second;
        auto& level = (side == Side::Buy) ? bids_[to_index(price)] : asks_[to_index(price)];

        for (auto& o : level) {
            if (o.id == id) {
                o.qty = 0;
                break;
            }
        }

        order_location_.erase(it);

        if (side == Side::Buy)
            refresh_best_bid();
        else
            refresh_best_ask();

        return true;
    }

    std::optional<Price> best_bid() const { return best_bid_; }
    std::optional<Price> best_ask() const { return best_ask_; }

private:
    using Level = std::vector<Order>;

    std::size_t to_index(Price price) const {
        auto idx = static_cast<std::size_t>(price - base_price_);
        assert(idx < MaxLevels);
        return idx;
    }

    std::vector<Trade> process_buy(Order order) {
        std::vector<Trade> trades;

        while (order.qty > 0 && best_ask_ && order.price >= *best_ask_) {
            auto& level = asks_[to_index(*best_ask_)];
            match_against_level(order, level, Side::Buy, trades);
            compact_level(level);
            if (level.empty()) advance_best_ask();
        }

        if (order.qty > 0) rest_order(order, Side::Buy);
        return trades;
    }

    std::vector<Trade> process_sell(Order order) {
        std::vector<Trade> trades;

        while (order.qty > 0 && best_bid_ && order.price <= *best_bid_) {
            auto& level = bids_[to_index(*best_bid_)];
            match_against_level(order, level, Side::Sell, trades);
            compact_level(level);
            if (level.empty()) advance_best_bid();
        }

        if (order.qty > 0) rest_order(order, Side::Sell);
        return trades;
    }

    void match_against_level(Order& aggressor, Level& level, Side aggressor_side,
                             std::vector<Trade>& trades) {
        for (auto& resting : level) {
            if (resting.qty == 0) continue;
            if (aggressor.qty == 0) break;

            Quantity fill = std::min(aggressor.qty, resting.qty);

            trades.push_back({
                .buy_order_id = (aggressor_side == Side::Buy) ? aggressor.id : resting.id,
                .sell_order_id = (aggressor_side == Side::Sell) ? aggressor.id : resting.id,
                .price = resting.price,
                .quantity = fill,
            });

            aggressor.qty -= fill;
            resting.qty -= fill;

            if (resting.qty == 0) order_location_.erase(resting.id);
        }
    }

    static void compact_level(Level& level) {
        auto it =
            std::find_if(level.begin(), level.end(), [](const Order& o) { return o.qty > 0; });
        level.erase(level.begin(), it);
    }

    void rest_order(const Order& order, Side side) {
        if (side == Side::Buy) {
            bids_[to_index(order.price)].push_back(order);
            order_location_[order.id] = {Side::Buy, order.price};
            if (!best_bid_ || order.price > *best_bid_) best_bid_ = order.price;
        } else {
            asks_[to_index(order.price)].push_back(order);
            order_location_[order.id] = {Side::Sell, order.price};
            if (!best_ask_ || order.price < *best_ask_) best_ask_ = order.price;
        }
    }

    void advance_best_ask() {
        if (!best_ask_) return;
        for (std::size_t i = to_index(*best_ask_) + 1; i < MaxLevels; ++i) {
            if (!asks_[i].empty()) {
                best_ask_ = base_price_ + static_cast<Price>(i);
                return;
            }
        }
        best_ask_.reset();
    }

    void advance_best_bid() {
        if (!best_bid_) return;
        for (std::size_t i = to_index(*best_bid_); i-- > 0;) {
            if (!bids_[i].empty()) {
                best_bid_ = base_price_ + static_cast<Price>(i);
                return;
            }
        }
        best_bid_.reset();
    }

    void refresh_best_bid() {
        best_bid_.reset();
        for (std::size_t i = MaxLevels; i-- > 0;) {
            if (!bids_[i].empty() && has_live_orders(bids_[i])) {
                best_bid_ = base_price_ + static_cast<Price>(i);
                return;
            }
        }
    }

    void refresh_best_ask() {
        best_ask_.reset();
        for (std::size_t i = 0; i < MaxLevels; ++i) {
            if (!asks_[i].empty() && has_live_orders(asks_[i])) {
                best_ask_ = base_price_ + static_cast<Price>(i);
                return;
            }
        }
    }

    static bool has_live_orders(const Level& level) {
        return std::any_of(level.begin(), level.end(), [](const Order& o) { return o.qty > 0; });
    }

    Price base_price_ = 0;
    alignas(kCacheLineSize) std::array<Level, MaxLevels> bids_{};
    alignas(kCacheLineSize) std::array<Level, MaxLevels> asks_{};
    std::optional<Price> best_bid_;
    std::optional<Price> best_ask_;
    std::unordered_map<OrderId, std::pair<Side, Price>> order_location_;
};

}  // namespace engine
