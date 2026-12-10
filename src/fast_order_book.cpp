#include "../include/fast_order_book.hpp"

#include <algorithm>

FastOrderBook::FastOrderBook(Price min_price, Price max_price,
                             std::size_t max_orders, std::size_t max_order_id)
    : min_price_(min_price),
      max_price_(max_price),
      num_levels_(static_cast<std::size_t>(max_price - min_price + 1)),
      bid_levels_(num_levels_),
      ask_levels_(num_levels_),
      pool_(max_orders),
      id_to_node_(max_order_id + 1, kNullIdx) {}

std::uint32_t FastOrderBook::allocate_node() {
    if (free_head_ != kNullIdx) {
        std::uint32_t idx = free_head_;
        free_head_ = pool_[idx].next;
        return idx;
    }
    if (next_unused_ < pool_.size()) {
        return next_unused_++;
    }
    pool_.emplace_back();
    next_unused_ = static_cast<std::uint32_t>(pool_.size());
    return next_unused_ - 1;
}

void FastOrderBook::release_node(std::uint32_t idx) noexcept {
    pool_[idx].active = false;
    pool_[idx].next = free_head_;
    free_head_ = idx;
}

void FastOrderBook::push_back_to_level(PriceLevel& level, std::uint32_t node_idx) noexcept {
    OrderNode& node = pool_[node_idx];
    node.prev = level.tail;
    node.next = kNullIdx;

    if (level.tail != kNullIdx) {
        pool_[level.tail].next = node_idx;
    } else {
        level.head = node_idx;
    }
    level.tail = node_idx;
    level.total_quantity += node.order.remaining_quantity;
}

void FastOrderBook::unlink_from_level(PriceLevel& level, std::uint32_t node_idx) noexcept {
    OrderNode& node = pool_[node_idx];

    if (node.prev != kNullIdx) {
        pool_[node.prev].next = node.next;
    } else {
        level.head = node.next;
    }

    if (node.next != kNullIdx) {
        pool_[node.next].prev = node.prev;
    } else {
        level.tail = node.prev;
    }

    level.total_quantity -= node.order.remaining_quantity;
    node.prev = kNullIdx;
    node.next = kNullIdx;
}

void FastOrderBook::advance_best_bid() noexcept {
    while (best_bid_idx_ >= 0 &&
           bid_levels_[static_cast<std::size_t>(best_bid_idx_)].empty()) {
        --best_bid_idx_;
    }
}

void FastOrderBook::advance_best_ask() noexcept {
    while (best_ask_idx_ >= 0 &&
           static_cast<std::size_t>(best_ask_idx_) < num_levels_ &&
           ask_levels_[static_cast<std::size_t>(best_ask_idx_)].empty()) {
        ++best_ask_idx_;
    }
    if (best_ask_idx_ >= static_cast<std::int64_t>(num_levels_)) {
        best_ask_idx_ = -1;
    }
}

bool FastOrderBook::can_fully_fill(Side side, Price price, Quantity quantity) const noexcept {
    std::uint64_t available = 0;

    if (side == Side::Buy) {
        if (best_ask_idx_ == -1 || price < min_price_) {
            return false;
        }
        std::int64_t max_idx = std::min<std::int64_t>(
            price - min_price_, static_cast<std::int64_t>(num_levels_) - 1);
        for (std::int64_t idx = best_ask_idx_; idx <= max_idx; ++idx) {
            available += ask_levels_[static_cast<std::size_t>(idx)].total_quantity;
            if (available >= quantity) {
                return true;
            }
        }
    } else {
        if (best_bid_idx_ == -1 || price > max_price_) {
            return false;
        }
        std::int64_t min_idx = std::max<std::int64_t>(0, price - min_price_);
        for (std::int64_t idx = best_bid_idx_; idx >= min_idx; --idx) {
            available += bid_levels_[static_cast<std::size_t>(idx)].total_quantity;
            if (available >= quantity) {
                return true;
            }
        }
    }

    return false;
}

void FastOrderBook::add_order(const Order& order, std::vector<Trade>& out_trades) {
    out_trades.clear();

    if (order.remaining_quantity == 0) {
        return;
    }
    if (order.id >= id_to_node_.size() || id_to_node_[order.id] != kNullIdx) {
        return;
    }
    if (order.type != OrderType::Market && !in_price_range(order.price)) {
        return;
    }
    if (order.type == OrderType::FillorKill &&
        !can_fully_fill(order.side, order.price, order.remaining_quantity)) {
        return;
    }

    Order incoming = order;

    if (incoming.side == Side::Buy) {
        while (incoming.remaining_quantity > 0 && best_ask_idx_ != -1) {
            Price ask_price = min_price_ + best_ask_idx_;
            if (incoming.type != OrderType::Market && incoming.price < ask_price) {
                break;
            }

            PriceLevel& level = ask_levels_[static_cast<std::size_t>(best_ask_idx_)];
            while (incoming.remaining_quantity > 0 && level.head != kNullIdx) {
                std::uint32_t maker_idx = level.head;
                Order& maker = pool_[maker_idx].order;
                Quantity trade_qty = std::min(incoming.remaining_quantity, maker.remaining_quantity);

                incoming.remaining_quantity -= trade_qty;
                maker.remaining_quantity -= trade_qty;
                level.total_quantity -= trade_qty;

                out_trades.push_back(Trade{
                    .maker_order_id = maker.id,
                    .taker_order_id = incoming.id,
                    .price = ask_price,
                    .quantity = trade_qty
                });

                if (maker.remaining_quantity == 0) {
                    id_to_node_[maker.id] = kNullIdx;
                    std::uint32_t next_idx = pool_[maker_idx].next;
                    level.head = next_idx;
                    if (next_idx != kNullIdx) {
                        pool_[next_idx].prev = kNullIdx;
                    } else {
                        level.tail = kNullIdx;
                    }
                    release_node(maker_idx);
                }
            }

            if (level.empty()) {
                advance_best_ask();
            }
        }

        if (incoming.remaining_quantity > 0 && incoming.type == OrderType::Limit) {
            std::uint32_t node_idx = allocate_node();
            pool_[node_idx].order = incoming;
            pool_[node_idx].active = true;

            std::size_t lvl_idx = price_to_idx(incoming.price);
            push_back_to_level(bid_levels_[lvl_idx], node_idx);
            id_to_node_[incoming.id] = node_idx;

            auto signed_idx = static_cast<std::int64_t>(lvl_idx);
            if (best_bid_idx_ == -1 || signed_idx > best_bid_idx_) {
                best_bid_idx_ = signed_idx;
            }
        }
    } else {  // Sell
        while (incoming.remaining_quantity > 0 && best_bid_idx_ != -1) {
            Price bid_price = min_price_ + best_bid_idx_;
            if (incoming.type != OrderType::Market && incoming.price > bid_price) {
                break;
            }

            PriceLevel& level = bid_levels_[static_cast<std::size_t>(best_bid_idx_)];
            while (incoming.remaining_quantity > 0 && level.head != kNullIdx) {
                std::uint32_t maker_idx = level.head;
                Order& maker = pool_[maker_idx].order;
                Quantity trade_qty = std::min(incoming.remaining_quantity, maker.remaining_quantity);

                incoming.remaining_quantity -= trade_qty;
                maker.remaining_quantity -= trade_qty;
                level.total_quantity -= trade_qty;

                out_trades.push_back(Trade{
                    .maker_order_id = maker.id,
                    .taker_order_id = incoming.id,
                    .price = bid_price,
                    .quantity = trade_qty
                });

                if (maker.remaining_quantity == 0) {
                    id_to_node_[maker.id] = kNullIdx;
                    std::uint32_t next_idx = pool_[maker_idx].next;
                    level.head = next_idx;
                    if (next_idx != kNullIdx) {
                        pool_[next_idx].prev = kNullIdx;
                    } else {
                        level.tail = kNullIdx;
                    }
                    release_node(maker_idx);
                }
            }

            if (level.empty()) {
                advance_best_bid();
            }
        }

        if (incoming.remaining_quantity > 0 && incoming.type == OrderType::Limit) {
            std::uint32_t node_idx = allocate_node();
            pool_[node_idx].order = incoming;
            pool_[node_idx].active = true;

            std::size_t lvl_idx = price_to_idx(incoming.price);
            push_back_to_level(ask_levels_[lvl_idx], node_idx);
            id_to_node_[incoming.id] = node_idx;

            auto signed_idx = static_cast<std::int64_t>(lvl_idx);
            if (best_ask_idx_ == -1 || signed_idx < best_ask_idx_) {
                best_ask_idx_ = signed_idx;
            }
        }
    }
}

bool FastOrderBook::cancel_order(OrderId order_id) {
    if (order_id >= id_to_node_.size()) {
        return false;
    }
    std::uint32_t node_idx = id_to_node_[order_id];
    if (node_idx == kNullIdx) {
        return false;
    }

    id_to_node_[order_id] = kNullIdx;
    const Order& ord = pool_[node_idx].order;
    std::size_t lvl_idx = price_to_idx(ord.price);

    if (ord.side == Side::Buy) {
        unlink_from_level(bid_levels_[lvl_idx], node_idx);
        release_node(node_idx);
        if (static_cast<std::int64_t>(lvl_idx) == best_bid_idx_ && bid_levels_[lvl_idx].empty()) {
            advance_best_bid();
        }
    } else {
        unlink_from_level(ask_levels_[lvl_idx], node_idx);
        release_node(node_idx);
        if (static_cast<std::int64_t>(lvl_idx) == best_ask_idx_ && ask_levels_[lvl_idx].empty()) {
            advance_best_ask();
        }
    }
    return true;
}

void FastOrderBook::modify_order(OrderId order_id, Price new_price, Quantity new_quantity,
                                 std::vector<Trade>& out_trades) {
    out_trades.clear();

    if (order_id >= id_to_node_.size() || id_to_node_[order_id] == kNullIdx) {
        return;
    }
    if (new_quantity == 0) {
        cancel_order(order_id);
        return;
    }

    std::uint32_t node_idx = id_to_node_[order_id];
    Order& existing = pool_[node_idx].order;

    // Fast path: shrinking size at the same price preserves FIFO priority
    if (new_price == existing.price && new_quantity <= existing.remaining_quantity) {
        Quantity reduction = existing.remaining_quantity - new_quantity;
        existing.remaining_quantity = new_quantity;
        std::size_t lvl_idx = price_to_idx(existing.price);
        if (existing.side == Side::Buy) {
            bid_levels_[lvl_idx].total_quantity -= reduction;
        } else {
            ask_levels_[lvl_idx].total_quantity -= reduction;
        }
        return;
    }

    if (!in_price_range(new_price)) {
        return;
    }

    // Slow path: price changed or size grew -> lose queue priority
    Side side = existing.side;
    cancel_order(order_id);
    add_order(Order{order_id, side, OrderType::Limit, new_price, new_quantity}, out_trades);
}

std::optional<Price> FastOrderBook::best_bid() const noexcept {
    if (best_bid_idx_ == -1) {
        return std::nullopt;
    }
    return min_price_ + best_bid_idx_;
}

std::optional<Price> FastOrderBook::best_ask() const noexcept {
    if (best_ask_idx_ == -1) {
        return std::nullopt;
    }
    return min_price_ + best_ask_idx_;
}

std::optional<Price> FastOrderBook::spread() const noexcept {
    if (best_bid_idx_ == -1 || best_ask_idx_ == -1) {
        return std::nullopt;
    }
    return best_ask_idx_ - best_bid_idx_;
}