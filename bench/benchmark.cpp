#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <numeric>
#include <thread>
#include <vector>

#include "engine/matching_engine.hpp"

using Clock = std::chrono::steady_clock;

static void print_latency(const char* label, std::vector<double>& samples) {
    std::sort(samples.begin(), samples.end());
    std::size_t n = samples.size();

    auto pct = [&](double p) { return samples[(std::size_t)(p * (double)(n - 1))]; };

    double mean = std::accumulate(samples.begin(), samples.end(), 0.0) / (double)n;

    std::printf("  %-22s  samples=%zu\n", label, n);
    std::printf("    mean   = %8.1f ns\n", mean);
    std::printf("    p50    = %8.1f ns\n", pct(0.50));
    std::printf("    p99    = %8.1f ns\n", pct(0.99));
    std::printf("    p99.9  = %8.1f ns\n\n", pct(0.999));
}

static void bench_order_book_latency() {
    using namespace engine;

    constexpr std::size_t kOps = 500'000;
    MatchingEngine<1024, 10'000> eng(0);

    std::vector<double> samples;
    samples.reserve(kOps);

    for (std::size_t i = 0; i < kOps; ++i) {
        Order order{.id = i + 1, .qty = 1};
        if (i % 2 == 0) {
            order.side = Side::Buy;
            order.price = 5000 - (Price)(i % 100);
        } else {
            order.side = Side::Sell;
            order.price = 5000 + (Price)(i % 100);
        }

        auto t0 = Clock::now();
        eng.process(order);
        auto t1 = Clock::now();

        samples.push_back(std::chrono::duration<double, std::nano>(t1 - t0).count());
    }

    print_latency("OrderBook add_order", samples);
}

static void bench_pipeline_throughput() {
    using namespace engine;

    constexpr std::size_t kOps = 1'000'000;
    std::atomic<std::size_t> trade_count{0};

    MatchingEngine<64 * 1024, 10'000> eng(
        0, [&](const Trade&) { trade_count.fetch_add(1, std::memory_order_relaxed); });

    auto t0 = Clock::now();

    for (std::size_t i = 0; i < kOps; ++i) {
        Order order{.id = i + 1, .qty = 1};
        if (i % 2 == 0) {
            order.side = Side::Buy;
            order.price = 5000 - (Price)(i % 200);
        } else {
            order.side = Side::Sell;
            order.price = 5000 + (Price)(i % 200);
        }

        while (!eng.submit(order)) std::this_thread::yield();
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    auto t1 = Clock::now();

    double elapsed = std::chrono::duration<double>(t1 - t0).count();
    std::printf("  %-22s  ops=%zu  elapsed=%.3fs  throughput=%.0f ops/sec\n", "Pipeline throughput",
                kOps, elapsed, (double)kOps / elapsed);
    std::printf("    trades: %zu\n\n", trade_count.load(std::memory_order_relaxed));
}

int main() {
    std::printf("=== Benchmarks ===\n\n");
    bench_order_book_latency();
    bench_pipeline_throughput();
}
