#include "../include/types.hpp"
#include <iostream>

//Create an order eg buy 100 shares at price 10050 and a trade

Order o{1, Side::Buy, OrderType::Limit,
     10050, 200, 150};

     