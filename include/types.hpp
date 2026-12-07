#pragma once

#include <cstdint>

//Type Aliases
using OrderId = std::uint64_t;
using Price = std::int64_t;
using Quantity = std::uint32_t;

//Scoped Enums
enum class Side : std::uint8_t {
    Buy,
    Sell
};

enum class OrderType : std::uint8_t {
    Limit
    //to add market, immediateOrCancel, FillorKill
};

struct Order{
    OrderId id{};
    Side side{Side::Buy};
    OrderType type{OrderType::Limit};
    Price price{};
    Quantity initial_quantity{};
    Quantity remaining_quantity{};
};

struct Trade{
    OrderId maker_order_id{}; //resting order already on book
    OrderId taker_order_id{}; //incoming order that crossed the spread
    Price price{};
    Quantity quantity{};
};