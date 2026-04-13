#pragma once

#include <functional>
#include <thread>
#include <stop_token>
#include <utility>

#include "order_book.hpp"
#include "spsc_queue.hpp"
#include "trade.hpp"
#include "types.hpp"

namespace engine {

template <std::size_t QueueCapacity = 64 * 1024, std::size_t MaxLevels = 10'000>
class MatchingEngine {
public:
    using TradeCallback = std::function<void(const Trade&)>;

    explicit MatchingEngine(Price base_price, TradeCallback on_trade = {})
        : book_(base_price),
          on_trade_(std::move(on_trade)),
          worker_([this](std::stop_token st) { run(st); }) {}

    ~MatchingEngine() = default;

    MatchingEngine(const MatchingEngine&) = delete;
    MatchingEngine& operator=(const MatchingEngine&) = delete;

    bool submit(const Order& order) { return queue_.try_push(order); }

    std::vector<Trade> process(const Order& order) {
        if (order.type == OrderType::Cancel) {
            book_.cancel_order(order.id);
            return {};
        }
        return book_.add_order(order);
    }

    std::optional<Price> best_bid() const { return book_.best_bid(); }
    std::optional<Price> best_ask() const { return book_.best_ask(); }

private:
    void run(std::stop_token stop) {
        while (!stop.stop_requested()) {
            if (auto order = queue_.try_pop())
                dispatch(*order);
            else
                std::this_thread::yield();
        }

        while (auto order = queue_.try_pop()) dispatch(*order);
    }

    void dispatch(const Order& order) {
        if (order.type == OrderType::Cancel) {
            book_.cancel_order(order.id);
            return;
        }

        auto trades = book_.add_order(order);
        if (on_trade_) {
            for (const auto& t : trades) on_trade_(t);
        }
    }

    OrderBook<MaxLevels> book_;
    TradeCallback on_trade_;
    SPSCQueue<Order, QueueCapacity> queue_;
    std::jthread worker_;  // must be last
};

}  // namespace engine
