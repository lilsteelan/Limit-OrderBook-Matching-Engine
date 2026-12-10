#include "types.hpp"

#include <functional>
#include <list>
#include <map>
#include <optional>
#include <vector>
#include <unordered_map>
#include <iterator>

class OrderBook {
public:
    OrderBook() = default;
    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;
    OrderBook(OrderBook&&) noexcept = default;
    OrderBook& operator=(OrderBook&&) noexcept = default;
    
    std::vector<Trade> add_order(Order order);

    std::optional<Price> best_bid() const;
    std::optional<Price> best_ask() const;
    std::optional<Price> spread() const;
    bool cancel_order(OrderId order_id);
    bool check_invariants() const;
    std::vector<Trade> modify_order(OrderId order_id, Price new_price, Quantity new_quantity);
private:
    //bids sorted highest -> lowest so bids_.begin() is the best bid
    std::map<Price, std::list<Order>, std::greater<Price>> bids_;

    //Asks sorted lowest -> highest (default) so asks_.begin() is the best ask
    std::map<Price, std::list<Order>> asks_;

    struct OrderLocation{
        Side side;
        Price price;
        std::list<Order>::iterator iterator;
    };

    std::unordered_map<OrderId, OrderLocation> order_index_;

    bool can_fully_fill(Side side, Price price, Quantity quantity) const;
};