#include "types.hpp"

#include <functional>
#include <list>
#include <map>
#include <optional>
#include <vector>

class OrderBook {
public:
    std::vector<Trade> add_order(Order order);

    std::optional<Price> best_bid() const;
    std::optional<Price> best_ask() const;
    std::optional<Price> spread() const;
private:
    //bids sorted highest -> lowest so bids_.begin() is the best bid
    std::map<Price, std::list<Order>, std::greater<Price>> bids_;

    //Asks sorted lowest -> highest (default) so asks_.begin() is the best ask
    std::map<Price, std::list<Order>> asks_;

};