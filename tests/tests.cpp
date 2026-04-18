#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

#include "engine/matching_engine.hpp"

static int g_passed = 0;
static int g_failed = 0;

#define ASSERT_TRUE(expr)                                               \
    do { if (!(expr)) {                                                 \
        std::printf("  FAIL  %s:%d  %s\n", __FILE__, __LINE__, #expr); \
        ++g_failed; return;                                             \
    }} while (false)

#define ASSERT_EQ(a, b) ASSERT_TRUE((a) == (b))

#define DECLARE_TEST(fn) int before_##fn = g_failed
#define RUN_TEST(fn) do {                                               \
    std::printf("  %-50s", #fn); fn();                                  \
    if (g_failed == before_##fn) { std::printf("PASS\n"); ++g_passed; } \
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
        for (int i = 0; i < 7; ++i)
            ASSERT_TRUE(q.try_push(round * 100 + i));
        for (int i = 0; i < 7; ++i)
            ASSERT_EQ(*q.try_pop(), round * 100 + i);
    }
    ASSERT_TRUE(q.empty());
}

int main() {
    std::printf("=== Tests ===\n\n");

    std::printf("SPSCQueue:\n");
    DECLARE_TEST(test_spsc_push_pop);   RUN_TEST(test_spsc_push_pop);
    DECLARE_TEST(test_spsc_full_queue); RUN_TEST(test_spsc_full_queue);
    DECLARE_TEST(test_spsc_empty_pop);  RUN_TEST(test_spsc_empty_pop);
    DECLARE_TEST(test_spsc_wraparound); RUN_TEST(test_spsc_wraparound);

    std::printf("\n---\n  %d passed, %d failed\n", g_passed, g_failed);
    return g_failed > 0 ? 1 : 0;
}
