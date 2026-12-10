#include "../include/order_book.hpp"

#include <algorithm>
#include <iostream>
#include <iterator>

std::vector<Trade> OrderBook::add_order(Order order) {
    std::vector<Trade> trades;

    if (order.remaining_quantity == 0 || order_index_.contains(order.id)) {
        return trades;
    }

    if (order.type == OrderType::FillorKill &&
        !can_fully_fill(order.side, order.price, order.remaining_quantity)) {
        return trades;  // Not enough liquidity, leave book untouched
    }

    if (order.side == Side::Buy) {
        while (order.remaining_quantity > 0 && !asks_.empty()) {
            auto best_ask_it = asks_.begin();
            Price ask_price = best_ask_it->first;
            if (order.type != OrderType::Market && order.price < ask_price) {
                break;
            }

            std::list<Order>& orders_at_level = best_ask_it->second;
            while (order.remaining_quantity > 0 && !orders_at_level.empty()) {
                Order& maker = orders_at_level.front();
                Quantity trade_qty = std::min(order.remaining_quantity, maker.remaining_quantity);

                order.remaining_quantity -= trade_qty;
                maker.remaining_quantity -= trade_qty;

                trades.push_back(Trade{
                    .maker_order_id = maker.id,
                    .taker_order_id = order.id,
                    .price = ask_price,
                    .quantity = trade_qty
                });

                if (maker.remaining_quantity == 0) {
                    order_index_.erase(maker.id);
                    orders_at_level.pop_front();
                }
            }

            if (orders_at_level.empty()) {
                asks_.erase(best_ask_it);
            }
        }

        if (order.remaining_quantity > 0 && order.type == OrderType::Limit) {
            auto& level = bids_[order.price];
            level.push_back(order);
            auto it = std::prev(level.end());
            order_index_[order.id] = OrderLocation{order.side, order.price, it};
        }
    } else {  // Sell
        while (order.remaining_quantity > 0 && !bids_.empty()) {
            auto best_bid_it = bids_.begin();
            Price bid_price = best_bid_it->first;
            if (order.type != OrderType::Market && order.price > bid_price) {
                break;
            }

            std::list<Order>& orders_at_level = best_bid_it->second;
            while (order.remaining_quantity > 0 && !orders_at_level.empty()) {
                Order& maker = orders_at_level.front();
                Quantity trade_qty = std::min(order.remaining_quantity, maker.remaining_quantity);

                order.remaining_quantity -= trade_qty;
                maker.remaining_quantity -= trade_qty;

                trades.push_back(Trade{
                    .maker_order_id = maker.id,
                    .taker_order_id = order.id,
                    .price = bid_price,
                    .quantity = trade_qty
                });

                if (maker.remaining_quantity == 0) {
                    order_index_.erase(maker.id);
                    orders_at_level.pop_front();
                }
            }

            if (orders_at_level.empty()) {
                bids_.erase(best_bid_it);
            }
        }

        if (order.remaining_quantity > 0 && order.type == OrderType::Limit) {
            auto& level = asks_[order.price];
            level.push_back(order);
            auto it = std::prev(level.end());
            order_index_[order.id] = OrderLocation{order.side, order.price, it};
        }
    }

    return trades;
}

bool OrderBook::cancel_order(OrderId order_id) {
    auto idx_it = order_index_.find(order_id);
    if (idx_it == order_index_.end()) {
        return false;
    }

    OrderLocation loc = idx_it->second;
    order_index_.erase(idx_it);

    if (loc.side == Side::Buy) {
        auto level_it = bids_.find(loc.price);
        level_it->second.erase(loc.iterator);
        if (level_it->second.empty()) {
            bids_.erase(level_it);
        }
    } else {
        auto level_it = asks_.find(loc.price);
        level_it->second.erase(loc.iterator);
        if (level_it->second.empty()) {
            asks_.erase(level_it);
        }
    }
    return true;
}

std::optional<Price> OrderBook::best_bid() const {
    if (bids_.empty()) {
        return std::nullopt;
    }
    return bids_.begin()->first;
}

std::optional<Price> OrderBook::best_ask() const {
    if (asks_.empty()) {
        return std::nullopt;
    }
    return asks_.begin()->first;
}

std::optional<Price> OrderBook::spread() const {
    if (asks_.empty() || bids_.empty()) {
        return std::nullopt;
    }
    return asks_.begin()->first - bids_.begin()->first;
}

bool OrderBook::can_fully_fill(Side side, Price price, Quantity quantity) const {
    std::uint64_t available = 0;

    if (side == Side::Buy) {
        for (const auto& [ask_price, orders] : asks_) {
            if (ask_price > price) {
                break;
            }
            for (const auto& o : orders) {
                available += o.remaining_quantity;
                if (available >= quantity) {
                    return true;
                }
            }
        }
    } else {
        for (const auto& [bid_price, orders] : bids_) {
            if (bid_price < price) {
                break;
            }
            for (const auto& o : orders) {
                available += o.remaining_quantity;
                if (available >= quantity) {
                    return true;
                }
            }
        }
    }

    return false;
}

std::vector<Trade> OrderBook::modify_order(OrderId order_id, Price new_price, Quantity new_quantity) {
    auto idx_it = order_index_.find(order_id);
    if (idx_it == order_index_.end()) {
        return {};
    }
    OrderLocation loc = idx_it->second;
    Order& existing = *loc.iterator;

    if (new_quantity == 0) {
        cancel_order(order_id);
        return {};
    }

    if (new_price == loc.price && new_quantity <= existing.remaining_quantity) {
        existing.remaining_quantity = new_quantity;
        return {};
    }

    Side side = loc.side;
    cancel_order(order_id);
    return add_order(Order{order_id, side, OrderType::Limit, new_price, new_quantity});
}

bool OrderBook::check_invariants() const {
    if (!bids_.empty() && !asks_.empty()) {
        if (bids_.begin()->first >= asks_.begin()->first) {
            std::cerr << "FAIL: crossed book\n";
            return false;
        }
    }

    std::size_t total_orders = 0;

    auto check_side = [&](const auto& book_side, Side expected_side) -> bool {
        for (const auto& [price, orders] : book_side) {
            if (orders.empty()) {
                std::cerr << "FAIL: empty ghost level\n";
                return false;
            }
            for (auto it = orders.begin(); it != orders.end(); ++it) {
                if (it->remaining_quantity == 0 || it->side != expected_side || it->price != price) {
                    std::cerr << "FAIL: invalid order field\n";
                    return false;
                }
                auto idx_it = order_index_.find(it->id);
                if (idx_it == order_index_.end() ||
                    idx_it->second.side != expected_side ||
                    idx_it->second.price != price ||
                    idx_it->second.iterator != it) {
                    std::cerr << "FAIL: order_index mismatch\n";
                    return false;
                }
                ++total_orders;
            }
        }
        return true;
    };

    if (!check_side(bids_, Side::Buy) || !check_side(asks_, Side::Sell)) {
        return false;
    }

    return total_orders == order_index_.size();
}