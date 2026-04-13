#include <chrono>
#include <cstdio>
#include <thread>

#include "engine/matching_engine.hpp"

int main() {
    using namespace engine;

    auto print_trade = [](const Trade& t) {
        std::printf("  TRADE  buy=%lu  sell=%lu  price=%ld  qty=%u\n",
                    (unsigned long)t.buy_order_id, (unsigned long)t.sell_order_id, (long)t.price,
                    t.quantity);
    };

    MatchingEngine engine(9000, print_trade);

    std::printf("[1] Posting resting orders...\n");
    engine.submit(
        {.id = 1, .side = Side::Buy, .type = OrderType::Limit, .price = 10000, .qty = 100});
    engine.submit(
        {.id = 2, .side = Side::Buy, .type = OrderType::Limit, .price = 10001, .qty = 50});
    engine.submit(
        {.id = 3, .side = Side::Sell, .type = OrderType::Limit, .price = 10005, .qty = 80});
    engine.submit(
        {.id = 4, .side = Side::Sell, .type = OrderType::Limit, .price = 10010, .qty = 200});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    std::printf("\n[2] Aggressive sell at 10000 (qty 120), sweeps bids\n");
    engine.submit(
        {.id = 5, .side = Side::Sell, .type = OrderType::Limit, .price = 10000, .qty = 120});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    std::printf("\n[3] Aggressive buy at 10010 (qty 100), sweeps asks\n");
    engine.submit(
        {.id = 6, .side = Side::Buy, .type = OrderType::Limit, .price = 10010, .qty = 100});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    std::printf("\n[4] Cancel order 1\n");
    engine.submit({.id = 1, .type = OrderType::Cancel});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    std::printf("\n[5] Done\n");
}
