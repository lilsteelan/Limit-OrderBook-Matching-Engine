#include "../include/types.hpp"
#include <iostream>
#include "../include/order_book.hpp"

//Create an order eg buy 100 shares at price 10050 and a trade

Order a{1, Side::Buy, OrderType::Limit,
     10000, 50, 50};

Order b{2, Side::Buy, OrderType::Limit,
     10005, 30, 30};

Order c{2, Side::Sell, OrderType::Limit,
          10010, 40, 40};

Order d{2, Side::Sell, OrderType::Limit,
               10020, 60, 60};
int main(){
     OrderBook book;

     book.add_order(a);
     book.add_order(b);
     book.add_order(c);
     book.add_order(d);

     // Check if best_bid() has a value before printing it with *
     if (auto bid = book.best_bid()) {
          std::cout << "Best Bid: " << *bid << '\n';  // Should print 10005
     }
     if (auto ask = book.best_ask()) {
          std::cout << "Best Ask: " << *ask << '\n';  // Should print 10010
     }
}