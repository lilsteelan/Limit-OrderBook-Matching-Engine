#include "../include/order_book.hpp"
#include <iostream>
#include <cassert>
#include <random>

void print_trades(const std::vector<Trade>& trades) {
    if (trades.empty()) {
        std::cout << "  (no trades)\n";
        return;
    }
    for (const auto& t : trades) {
        std::cout << "  TRADE: maker #" << t.maker_order_id
                  << " <-> taker #" << t.taker_order_id
                  << " | qty=" << t.quantity
                  << " @ price=" << t.price << '\n';
    }
}

void print_bbo(const OrderBook& book) {
    std::cout << "  BBO: bid=" << (book.best_bid() ? std::to_string(*book.best_bid()) : "none")
              << " | ask=" << (book.best_ask() ? std::to_string(*book.best_ask()) : "none")
              << '\n';
}

void run_fuzzer() {
     OrderBook book;
     std::mt19937_64 rng(42);  // Fixed seed so failures are 100% reproducible!
 
     Price mid = 100000;
     OrderId next_id = 1;
     std::vector<OrderId> active_ids;
 
     std::uniform_int_distribution<int> op_dist(0, 99);
     std::uniform_int_distribution<int> side_dist(0, 1);
     std::uniform_int_distribution<int> offset_dist(-20, 20);
     std::uniform_int_distribution<Quantity> qty_dist(1, 200);
     std::uniform_int_distribution<int> mid_step(-1, 1);
 
     for (int i = 0; i < 50000; ++i) {
         if (i % 250 == 0) mid += mid_step(rng);  // Random-walk the mid-price
 
         int op = op_dist(rng);
         if (op < 55 || active_ids.empty()) {
             // 55% Add (mix of Limit, IOC, FOK, Market)
             Side side = (side_dist(rng) == 0) ? Side::Buy : Side::Sell;
             Price price = mid + offset_dist(rng);
             Quantity qty = qty_dist(rng);
 
             OrderType type = OrderType::Limit;
             if (op >= 48 && op < 51) type = OrderType::ImmediateOrCancel;
             else if (op >= 51 && op < 53) type = OrderType::FillorKill;
             else if (op >= 53) type = OrderType::Market;
 
             OrderId id = next_id++;
             book.add_order(Order{id, side, type, price, qty});
             active_ids.push_back(id);
         } else if (op < 85) {
             // 30% Cancel
             std::uniform_int_distribution<std::size_t> pick(0, active_ids.size() - 1);
             std::size_t idx = pick(rng);
             book.cancel_order(active_ids[idx]);
             active_ids[idx] = active_ids.back();
             active_ids.pop_back();
         } else {
             // 15% Modify
             std::uniform_int_distribution<std::size_t> pick(0, active_ids.size() - 1);
             OrderId id = active_ids[pick(rng)];
             book.modify_order(id, mid + offset_dist(rng), qty_dist(rng));
         }
 
         if (i % 500 == 0) {
             assert(book.check_invariants());
         }
     }
 
     assert(book.check_invariants());
     std::cout << "\n[PASS] 50,000-op randomized fuzzer passed all invariants!\n";
}


int main() {
    OrderBook book;

    //Tests are AI generated

    // Seed 3 resting sell orders (no trades expected)
    book.add_order(Order{1, Side::Sell, OrderType::Limit, 10010, 25});
    book.add_order(Order{2, Side::Sell, OrderType::Limit, 10010, 35});
    book.add_order(Order{3, Side::Sell, OrderType::Limit, 10015, 50});

    std::cout << "--- Test 1: FIFO + Multi-level Buy sweep ---\n";
    auto t1 = book.add_order(Order{4, Side::Buy, OrderType::Limit, 10015, 80});
    print_trades(t1);
    print_bbo(book);

    std::cout << "\n--- Test 2: Price improvement + leftover rests ---\n";
    auto t2 = book.add_order(Order{5, Side::Buy, OrderType::Limit, 10020, 50});
    print_trades(t2);
    print_bbo(book);

    std::cout << "\n--- Test 3: Sell crossing resting bid ---\n";
    auto t3 = book.add_order(Order{6, Side::Sell, OrderType::Limit, 10010, 10});
    print_trades(t3);
    print_bbo(book);

    std::cout << "\n--- Test 4: Cancel best ask + double cancel ---\n";
    OrderBook cancel_book;
    cancel_book.add_order(Order{1, Side::Sell, OrderType::Limit, 10010, 25});
    cancel_book.add_order(Order{2, Side::Sell, OrderType::Limit, 10015, 40});

    // Cancel #1 -> should return true, and best_ask should jump from 10010 to 10015
    std::cout << "  cancel #1: " << std::boolalpha << cancel_book.cancel_order(1) << '\n';
    print_bbo(cancel_book);

    // Canceling #1 a second time (or a fake ID) -> should return false
    std::cout << "  cancel #1 again: " << cancel_book.cancel_order(1) << '\n';
    std::cout << "  cancel #999:     " << cancel_book.cancel_order(999) << '\n';

    std::cout << "\n--- Test 5: Cancel middle of FIFO queue ---\n";
    cancel_book.add_order(Order{10, Side::Sell, OrderType::Limit, 10010, 20});
    cancel_book.add_order(Order{11, Side::Sell, OrderType::Limit, 10010, 30});
    cancel_book.add_order(Order{12, Side::Sell, OrderType::Limit, 10010, 25});

    // Pull #11 out of the middle of the queue at 10010
    std::cout << "  cancel #11 (middle): " << cancel_book.cancel_order(11) << '\n';

    // Buy 45 @ 10010 -> should match #10 (20) and #12 (25), completely skipping #11!
    auto t5 = cancel_book.add_order(Order{20, Side::Buy, OrderType::Limit, 10010, 45});
    print_trades(t5);

    std::cout << "\n--- Test 6: Cancel an already-filled order ---\n";
    // #10 was fully filled above -> cancel must return false (proves order_index_ was cleaned up!)
    std::cout << "  cancel #10 (already filled): " << cancel_book.cancel_order(10) << '\n';
    print_bbo(cancel_book);  // Should be back to ask=10015 (order #2)

    std::cout << "\n--- Test 7: Modify queue priority ---\n";
    OrderBook mod_book;
    mod_book.add_order(Order{1, Side::Buy, OrderType::Limit, 10000, 50});
    mod_book.add_order(Order{2, Side::Buy, OrderType::Limit, 10000, 50});

    // Shrink #1 (50 -> 30): keeps FIFO priority ahead of #2
    mod_book.modify_order(1, 10000, 30);
    auto m1 = mod_book.add_order(Order{10, Side::Sell, OrderType::ImmediateOrCancel, 10000, 20});
    print_trades(m1);  // Should fill maker #1!

    // Grow #1 (remaining 10 -> 40): loses priority -> moves behind #2
    mod_book.modify_order(1, 10000, 40);
    auto m2 = mod_book.add_order(Order{11, Side::Sell, OrderType::ImmediateOrCancel, 10000, 25});
    print_trades(m2);  // Should now fill maker #2!

    run_fuzzer();
}

