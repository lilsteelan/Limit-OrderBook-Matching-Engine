#include "../include/order_book.hpp"
#include <optional>
#include <stdatomic.h>

std::vector<Trade> OrderBook::add_order(Order order){
    std::vector<Trade> trades;

    if (order.side == Side::Buy){
        //Keep matching while the incoming order isn't done AND there are asks to match against
        while(order.remaining_quantity > 0 && !asks_.empty()){
            auto best_ask_it = asks_.begin(); //Set iterator to lowest ask level
            Price ask_price = best_ask_it->first;

            if(order.price < ask_price){
                break; //Buyer cannot afford cheapest seller
            }

            //Store as reference so order book is updated
            std::list<Order>& orders_at_level = best_ask_it->second;

            while(order.remaining_quantity > 0 && !orders_at_level.empty()){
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

                if (maker.remaining_quantity == 0){
                    orders_at_level.pop_front(); //Maker fully filled -> remove from queue
                }
            }

            if(orders_at_level.empty()){
                asks_.erase(best_ask_it);
            }
        }

        //Anything left over rests on bid side
        if (order.remaining_quantity > 0){
            bids_[order.price].push_back(order);
        }
    } else { //SELL
        while(order.remaining_quantity > 0 && !bids_.empty()){
            auto best_bid_it = bids_.begin(); //Highest bid
            Price bid_price = best_bid_it->first;

            if(order.price > bid_price){
                break; //Seller wants more than the highest buyer will pay
            }

            //Store as reference so order book is updated
            std::list<Order>& orders_at_level = best_bid_it->second;

            while(order.remaining_quantity > 0 && !orders_at_level.empty()){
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

                if (maker.remaining_quantity == 0){
                    orders_at_level.pop_front(); //Maker fully filled -> remove from queue
                }
            }

            if(orders_at_level.empty()){
                bids_.erase(best_bid_it);
            }
        }
        //Anything left over rests on ask side
        if (order.remaining_quantity > 0){
            asks_[order.price].push_back(order);
        }
    }

    return trades;
}

std::optional<Price> OrderBook::best_bid() const{
    if (bids_.empty()){
        return std::nullopt;
    }
    return bids_.begin()->first; //first entry is always highest bid
}

std::optional<Price> OrderBook::best_ask() const{
    if(asks_.empty()){
        return std::nullopt;
    }
    return asks_.begin()->first; //first entry will always be lowest ask price
}

std::optional<Price> OrderBook::spread() const{
    if(asks_.empty() || bids_.empty()){
        return std::nullopt;
    }
    return Price (asks_.begin()->first) - (bids_.begin()->first);
}