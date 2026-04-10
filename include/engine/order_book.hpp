#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <unordered_map>
#include <vector>

#include "trade.hpp"
#include "types.hpp"

namespace engine {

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
        rest_order(order, order.side);
        return {};
    }

    std::optional<Price> best_bid() const { return best_bid_; }
    std::optional<Price> best_ask() const { return best_ask_; }

private:
    using Level = std::vector<Order>;

    std::size_t to_index(Price price) const {
        return static_cast<std::size_t>(price - base_price_);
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

    Price base_price_ = 0;
    alignas(kCacheLineSize) std::array<Level, MaxLevels> bids_{};
    alignas(kCacheLineSize) std::array<Level, MaxLevels> asks_{};
    std::optional<Price> best_bid_;
    std::optional<Price> best_ask_;
    std::unordered_map<OrderId, std::pair<Side, Price>> order_location_;
};

}
