#pragma once

#include <cstdint>

namespace engine {

using OrderId = std::uint64_t;
using Price = std::int64_t;  // ticks, e.g. cents
using Quantity = std::uint32_t;

enum class Side : std::uint8_t { Buy, Sell };
enum class OrderType : std::uint8_t { Limit, Cancel };

constexpr std::size_t kCacheLineSize = 64;

struct alignas(kCacheLineSize) Order {
    OrderId id = 0;
    Side side = Side::Buy;
    OrderType type = OrderType::Limit;
    Price price = 0;
    Quantity qty = 0;
};

}
