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
    Limit,
    Market,
    ImmediateOrCancel,
    FillorKill
};

struct Order {
    OrderId id{};
    Side side{Side::Buy};
    OrderType type{OrderType::Limit};
    Price price{};
    Quantity initial_quantity{};
    Quantity remaining_quantity{};

    //5 argument constructor
    Order(OrderId order_id, Side order_side, OrderType order_type,
          Price order_price, Quantity quantity)
        : id(order_id),
          side(order_side),
          type(order_type),
          price(order_price),
          initial_quantity(quantity),
          remaining_quantity(quantity) {}
};

struct Trade{
    OrderId maker_order_id{}; //resting order already on book
    OrderId taker_order_id{}; //incoming order that crossed the spread
    Price price{};
    Quantity quantity{};
    bool operator==(const Trade&) const = default;
};