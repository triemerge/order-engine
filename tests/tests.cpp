#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

#include "engine/matching_engine.hpp"

static int g_passed = 0;
static int g_failed = 0;

#define ASSERT_TRUE(expr)                                                  \
    do {                                                                   \
        if (!(expr)) {                                                     \
            std::printf("  FAIL  %s:%d  %s\n", __FILE__, __LINE__, #expr); \
            ++g_failed;                                                    \
            return;                                                        \
        }                                                                  \
    } while (false)

#define ASSERT_EQ(a, b) ASSERT_TRUE((a) == (b))

#define DECLARE_TEST(fn) int before_##fn = g_failed
#define RUN_TEST(fn)                   \
    do {                               \
        std::printf("  %-50s", #fn);   \
        fn();                          \
        if (g_failed == before_##fn) { \
            std::printf("PASS\n");     \
            ++g_passed;                \
        }                              \
    } while (false)

// spsc queue

static void test_spsc_push_pop() {
    using namespace engine;
    SPSCQueue<int, 4> q;

    ASSERT_TRUE(q.empty());
    ASSERT_TRUE(q.try_push(42));
    ASSERT_TRUE(!q.empty());

    auto val = q.try_pop();
    ASSERT_TRUE(val.has_value());
    ASSERT_EQ(*val, 42);
    ASSERT_TRUE(q.empty());
}

static void test_spsc_full_queue() {
    using namespace engine;
    SPSCQueue<int, 4> q;

    ASSERT_TRUE(q.try_push(1));
    ASSERT_TRUE(q.try_push(2));
    ASSERT_TRUE(q.try_push(3));
    ASSERT_TRUE(!q.try_push(4));

    ASSERT_EQ(*q.try_pop(), 1);
    ASSERT_TRUE(q.try_push(4));
    ASSERT_EQ(*q.try_pop(), 2);
    ASSERT_EQ(*q.try_pop(), 3);
    ASSERT_EQ(*q.try_pop(), 4);
    ASSERT_TRUE(q.empty());
}

static void test_spsc_empty_pop() {
    using namespace engine;
    SPSCQueue<int, 4> q;
    ASSERT_TRUE(!q.try_pop().has_value());
}

static void test_spsc_wraparound() {
    using namespace engine;
    SPSCQueue<int, 8> q;

    for (int round = 0; round < 5; ++round) {
        for (int i = 0; i < 7; ++i) ASSERT_TRUE(q.try_push(round * 100 + i));
        for (int i = 0; i < 7; ++i) ASSERT_EQ(*q.try_pop(), round * 100 + i);
    }
    ASSERT_TRUE(q.empty());
}

static void test_spsc_concurrent() {
    using namespace engine;
    SPSCQueue<std::uint64_t, 1024> q;
    constexpr std::size_t kCount = 100'000;

    std::atomic<bool> done{false};
    std::uint64_t sum = 0;

    std::jthread consumer([&](std::stop_token) {
        std::size_t received = 0;
        while (received < kCount) {
            if (auto val = q.try_pop()) {
                sum += *val;
                ++received;
            } else
                std::this_thread::yield();
        }
        done.store(true, std::memory_order_release);
    });

    for (std::uint64_t i = 0; i < kCount; ++i)
        while (!q.try_push(i)) std::this_thread::yield();

    while (!done.load(std::memory_order_acquire)) std::this_thread::yield();

    ASSERT_EQ(sum, (kCount - 1) * kCount / 2);
}

// order book

static void test_book_resting_orders() {
    using namespace engine;
    OrderBook<2000> book(9000);

    auto trades = book.add_order(
        {.id = 1, .side = Side::Buy, .type = OrderType::Limit, .price = 10000, .qty = 100});
    ASSERT_TRUE(trades.empty());
    ASSERT_EQ(*book.best_bid(), 10000);
    ASSERT_TRUE(!book.best_ask().has_value());

    trades = book.add_order(
        {.id = 2, .side = Side::Sell, .type = OrderType::Limit, .price = 10005, .qty = 80});
    ASSERT_TRUE(trades.empty());
    ASSERT_EQ(*book.best_ask(), 10005);
}

static void test_book_exact_cross() {
    using namespace engine;
    OrderBook<2000> book(9000);

    (void)book.add_order(
        {.id = 1, .side = Side::Buy, .type = OrderType::Limit, .price = 10000, .qty = 50});
    auto trades = book.add_order(
        {.id = 2, .side = Side::Sell, .type = OrderType::Limit, .price = 10000, .qty = 50});

    ASSERT_EQ(trades.size(), 1u);
    ASSERT_EQ(trades[0].buy_order_id, 1u);
    ASSERT_EQ(trades[0].sell_order_id, 2u);
    ASSERT_EQ(trades[0].price, 10000);
    ASSERT_EQ(trades[0].quantity, 50u);
    ASSERT_TRUE(!book.best_bid().has_value());
    ASSERT_TRUE(!book.best_ask().has_value());
}

static void test_book_partial_fill() {
    using namespace engine;
    OrderBook<2000> book(9000);

    (void)book.add_order(
        {.id = 1, .side = Side::Buy, .type = OrderType::Limit, .price = 10000, .qty = 100});
    auto trades = book.add_order(
        {.id = 2, .side = Side::Sell, .type = OrderType::Limit, .price = 10000, .qty = 40});

    ASSERT_EQ(trades.size(), 1u);
    ASSERT_EQ(trades[0].quantity, 40u);
    ASSERT_EQ(*book.best_bid(), 10000);
}

static void test_book_multi_level_sweep() {
    using namespace engine;
    OrderBook<2000> book(9000);

    (void)book.add_order(
        {.id = 1, .side = Side::Sell, .type = OrderType::Limit, .price = 10005, .qty = 50});
    (void)book.add_order(
        {.id = 2, .side = Side::Sell, .type = OrderType::Limit, .price = 10010, .qty = 30});

    auto trades = book.add_order(
        {.id = 3, .side = Side::Buy, .type = OrderType::Limit, .price = 10010, .qty = 70});

    ASSERT_EQ(trades.size(), 2u);
    ASSERT_EQ(trades[0].price, 10005);
    ASSERT_EQ(trades[0].quantity, 50u);
    ASSERT_EQ(trades[1].price, 10010);
    ASSERT_EQ(trades[1].quantity, 20u);
    ASSERT_EQ(*book.best_ask(), 10010);
}

static void test_book_price_time_priority() {
    using namespace engine;
    OrderBook<2000> book(9000);

    (void)book.add_order(
        {.id = 1, .side = Side::Buy, .type = OrderType::Limit, .price = 10000, .qty = 30});
    (void)book.add_order(
        {.id = 2, .side = Side::Buy, .type = OrderType::Limit, .price = 10000, .qty = 30});

    auto trades = book.add_order(
        {.id = 3, .side = Side::Sell, .type = OrderType::Limit, .price = 10000, .qty = 30});

    ASSERT_EQ(trades.size(), 1u);
    ASSERT_EQ(trades[0].buy_order_id, 1u);
}

static void test_book_cancel() {
    using namespace engine;
    OrderBook<2000> book(9000);

    (void)book.add_order(
        {.id = 1, .side = Side::Buy, .type = OrderType::Limit, .price = 10000, .qty = 100});

    ASSERT_TRUE(book.cancel_order(1));
    ASSERT_TRUE(!book.best_bid().has_value());
    ASSERT_TRUE(!book.cancel_order(1));
}

static void test_book_cancel_nonexistent() {
    using namespace engine;
    OrderBook<2000> book(9000);
    ASSERT_TRUE(!book.cancel_order(999));
}

// matching engine

static void test_engine_end_to_end() {
    using namespace engine;

    std::vector<Trade> collected;
    MatchingEngine<1024, 2000> eng(9000, [&](const Trade& t) { collected.push_back(t); });

    eng.submit({.id = 1, .side = Side::Buy, .type = OrderType::Limit, .price = 10000, .qty = 100});
    eng.submit({.id = 2, .side = Side::Sell, .type = OrderType::Limit, .price = 10000, .qty = 60});

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    ASSERT_EQ(collected.size(), 1u);
    ASSERT_EQ(collected[0].quantity, 60u);
}

static void test_engine_cancel() {
    using namespace engine;

    std::vector<Trade> collected;
    MatchingEngine<1024, 2000> eng(9000, [&](const Trade& t) { collected.push_back(t); });

    eng.submit({.id = 1, .side = Side::Buy, .type = OrderType::Limit, .price = 10000, .qty = 100});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    eng.submit({.id = 1, .type = OrderType::Cancel});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    eng.submit({.id = 2, .side = Side::Sell, .type = OrderType::Limit, .price = 10000, .qty = 100});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    ASSERT_TRUE(collected.empty());
}

int main() {
    std::printf("=== Tests ===\n\n");

    std::printf("SPSCQueue:\n");
    DECLARE_TEST(test_spsc_push_pop);
    RUN_TEST(test_spsc_push_pop);
    DECLARE_TEST(test_spsc_full_queue);
    RUN_TEST(test_spsc_full_queue);
    DECLARE_TEST(test_spsc_empty_pop);
    RUN_TEST(test_spsc_empty_pop);
    DECLARE_TEST(test_spsc_wraparound);
    RUN_TEST(test_spsc_wraparound);
    DECLARE_TEST(test_spsc_concurrent);
    RUN_TEST(test_spsc_concurrent);

    std::printf("\nOrderBook:\n");
    DECLARE_TEST(test_book_resting_orders);
    RUN_TEST(test_book_resting_orders);
    DECLARE_TEST(test_book_exact_cross);
    RUN_TEST(test_book_exact_cross);
    DECLARE_TEST(test_book_partial_fill);
    RUN_TEST(test_book_partial_fill);
    DECLARE_TEST(test_book_multi_level_sweep);
    RUN_TEST(test_book_multi_level_sweep);
    DECLARE_TEST(test_book_price_time_priority);
    RUN_TEST(test_book_price_time_priority);
    DECLARE_TEST(test_book_cancel);
    RUN_TEST(test_book_cancel);
    DECLARE_TEST(test_book_cancel_nonexistent);
    RUN_TEST(test_book_cancel_nonexistent);

    std::printf("\nMatchingEngine:\n");
    DECLARE_TEST(test_engine_end_to_end);
    RUN_TEST(test_engine_end_to_end);
    DECLARE_TEST(test_engine_cancel);
    RUN_TEST(test_engine_cancel);

    std::printf("\n---\n  %d passed, %d failed\n", g_passed, g_failed);
    return g_failed > 0 ? 1 : 0;
}
