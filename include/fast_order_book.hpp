#pragma once

#include "types.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

class FastOrderBook {
public:
    static constexpr std::uint32_t kNullIdx = std::numeric_limits<std::uint32_t>::max();

    // Pre-allocate all memory upfront so the matching hot path does no heap allocations.
    FastOrderBook(Price min_price = 90000,
                  Price max_price = 110000,
                  std::size_t max_orders = 300000,
                  std::size_t max_order_id = 300000);

    void add_order(const Order& order, std::vector<Trade>& out_trades);
    bool cancel_order(OrderId order_id);
    void modify_order(OrderId order_id, Price new_price, Quantity new_quantity,
                      std::vector<Trade>& out_trades);

    std::optional<Price> best_bid() const noexcept;
    std::optional<Price> best_ask() const noexcept;
    std::optional<Price> spread() const noexcept;

private:
    struct OrderNode {
        Order order{0, Side::Buy, OrderType::Limit, 0, 0};
        std::uint32_t prev{kNullIdx};
        std::uint32_t next{kNullIdx};
        bool active{false};
    };

    struct PriceLevel {
        std::uint32_t head{kNullIdx};
        std::uint32_t tail{kNullIdx};
        std::uint64_t total_quantity{0};

        bool empty() const noexcept { return head == kNullIdx; }
    };

    // Object pool helpers (O(1), zero malloc/free)
    std::uint32_t allocate_node();
    void release_node(std::uint32_t idx) noexcept;

    // Intrusive doubly-linked list helpers (O(1))
    void push_back_to_level(PriceLevel& level, std::uint32_t node_idx) noexcept;
    void unlink_from_level(PriceLevel& level, std::uint32_t node_idx) noexcept;

    // Price <-> array index conversion
    std::size_t price_to_idx(Price price) const noexcept {
        return static_cast<std::size_t>(price - min_price_);
    }
    bool in_price_range(Price price) const noexcept {
        return price >= min_price_ && price <= max_price_;
    }

    bool can_fully_fill(Side side, Price price, Quantity quantity) const noexcept;
    void advance_best_bid() noexcept;
    void advance_best_ask() noexcept;

    Price min_price_;
    Price max_price_;
    std::size_t num_levels_;

    std::vector<PriceLevel> bid_levels_;
    std::vector<PriceLevel> ask_levels_;
    std::int64_t best_bid_idx_{-1};
    std::int64_t best_ask_idx_{-1};

    std::vector<OrderNode> pool_;
    std::uint32_t free_head_{kNullIdx};
    std::uint32_t next_unused_{0};

    std::vector<std::uint32_t> id_to_node_;
};