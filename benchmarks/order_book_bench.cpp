#include "../include/fast_order_book.hpp"
#include "../include/order_book.hpp"

//Bench AI generated

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <string_view>
#include <vector>

using Clock = std::chrono::steady_clock;

enum class EventKind : std::uint8_t { Add, Cancel, Modify };

struct BenchEvent {
    EventKind kind;
    OrderId id;
    Side side;
    Price price;
    Quantity quantity;
};

struct BenchResult {
    double mops_per_sec{};
    double mean_ns{};
    std::int64_t p50_ns{};
    std::int64_t p95_ns{};
    std::int64_t p99_ns{};
    std::int64_t p999_ns{};
    std::int64_t max_ns{};
    std::size_t total_trades{};
};

void print_row(std::string_view name, const BenchResult& r) {
    std::cout << std::left << std::setw(22) << name
              << std::right << std::fixed << std::setprecision(2)
              << std::setw(10) << r.mops_per_sec
              << std::setprecision(1)
              << std::setw(10) << r.mean_ns
              << std::setw(8) << r.p50_ns
              << std::setw(8) << r.p95_ns
              << std::setw(8) << r.p99_ns
              << std::setw(9) << r.p999_ns
              << std::setw(10) << r.max_ns << '\n';
}

int main() {
    constexpr std::size_t kWarmupOrders = 5000;
    constexpr std::size_t kNumEvents    = 250000;
    constexpr Price       kStartMid     = 100000;

    // Pre-generate warmup seed orders
    std::vector<Order> seed_orders;
    seed_orders.reserve(kWarmupOrders);
    std::mt19937_64 seed_rng(99);
    std::uniform_int_distribution<Price> depth(1, 50);
    std::uniform_int_distribution<Quantity> seed_qty(10, 500);
    for (std::size_t i = 1; i <= kWarmupOrders; ++i) {
        Side side = (i % 2 == 0) ? Side::Buy : Side::Sell;
        Price p = (side == Side::Buy) ? (kStartMid - depth(seed_rng)) : (kStartMid + depth(seed_rng));
        seed_orders.emplace_back(i, side, OrderType::Limit, p, seed_qty(seed_rng));
    }

    // Pre-generate 250,000 realistic near-BBO events
    std::vector<BenchEvent> events;
    events.reserve(kNumEvents);
    std::vector<OrderId> active_ids;
    active_ids.reserve(kWarmupOrders + kNumEvents);
    for (OrderId i = 1; i <= kWarmupOrders; ++i) active_ids.push_back(i);

    std::mt19937_64 rng(1337);
    std::uniform_int_distribution<int> op_dist(0, 99);
    std::uniform_int_distribution<int> side_dist(0, 1);
    std::normal_distribution<double> offset_dist(0.0, 6.0);
    std::uniform_int_distribution<Quantity> qty_dist(1, 500);
    std::uniform_int_distribution<int> mid_step(-1, 1);

    Price mid = kStartMid;
    OrderId next_id = kWarmupOrders + 1;

    for (std::size_t i = 0; i < kNumEvents; ++i) {
        if (i % 500 == 0) mid += mid_step(rng);
        int op = op_dist(rng);

        if (op < 52 || active_ids.empty()) {
            Side side = (side_dist(rng) == 0) ? Side::Buy : Side::Sell;
            Price offset = static_cast<Price>(offset_dist(rng));
            Price p = (side == Side::Buy) ? (mid - 1 + offset) : (mid + 1 + offset);
            OrderId id = next_id++;
            active_ids.push_back(id);
            events.push_back({EventKind::Add, id, side, p, qty_dist(rng)});
        } else if (op < 88) {
            std::uniform_int_distribution<std::size_t> pick(0, active_ids.size() - 1);
            std::size_t idx = pick(rng);
            OrderId id = active_ids[idx];
            active_ids[idx] = active_ids.back();
            active_ids.pop_back();
            events.push_back({EventKind::Cancel, id, Side::Buy, 0, 0});
        } else {
            std::uniform_int_distribution<std::size_t> pick(0, active_ids.size() - 1);
            OrderId id = active_ids[pick(rng)];
            Price p = mid + static_cast<Price>(offset_dist(rng));
            events.push_back({EventKind::Modify, id, Side::Buy, p, qty_dist(rng)});
        }
    }

    auto summarize = [&](double sec, std::size_t trades, std::vector<std::int64_t>& lats) {
        std::sort(lats.begin(), lats.end());
        auto pct = [&](double p) {
            return lats[static_cast<std::size_t>(p * static_cast<double>(lats.size() - 1))];
        };
        double mean = std::accumulate(lats.begin(), lats.end(), 0.0) / static_cast<double>(lats.size());
        return BenchResult{
            static_cast<double>(kNumEvents) / sec / 1e6,
            mean, pct(0.50), pct(0.95), pct(0.99), pct(0.999), lats.back(), trades
        };
    };

    // --- Benchmark v1 (STL OrderBook) ---
    BenchResult r1;
    {
        OrderBook tp_book;
        for (const auto& o : seed_orders) tp_book.add_order(o);
        std::size_t trades = 0;
        auto t0 = Clock::now();
        for (const auto& ev : events) {
            if (ev.kind == EventKind::Add)
                trades += tp_book.add_order(Order{ev.id, ev.side, OrderType::Limit, ev.price, ev.quantity}).size();
            else if (ev.kind == EventKind::Cancel)
                tp_book.cancel_order(ev.id);
            else
                trades += tp_book.modify_order(ev.id, ev.price, ev.quantity).size();
        }
        double sec = std::chrono::duration<double>(Clock::now() - t0).count();

        OrderBook lat_book;
        for (const auto& o : seed_orders) lat_book.add_order(o);
        std::vector<std::int64_t> lats;
        lats.reserve(kNumEvents);
        for (const auto& ev : events) {
            auto s = Clock::now();
            if (ev.kind == EventKind::Add)
                lat_book.add_order(Order{ev.id, ev.side, OrderType::Limit, ev.price, ev.quantity});
            else if (ev.kind == EventKind::Cancel)
                lat_book.cancel_order(ev.id);
            else
                lat_book.modify_order(ev.id, ev.price, ev.quantity);
            lats.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - s).count());
        }
        r1 = summarize(sec, trades, lats);
    }

    // --- Benchmark v2 (FastOrderBook) ---
    BenchResult r2;
    {
        std::vector<Trade> trade_buf;
        trade_buf.reserve(64);

        FastOrderBook tp_book;
        for (const auto& o : seed_orders) tp_book.add_order(o, trade_buf);
        std::size_t trades = 0;
        auto t0 = Clock::now();
        for (const auto& ev : events) {
            if (ev.kind == EventKind::Add) {
                tp_book.add_order(Order{ev.id, ev.side, OrderType::Limit, ev.price, ev.quantity}, trade_buf);
                trades += trade_buf.size();
            } else if (ev.kind == EventKind::Cancel) {
                tp_book.cancel_order(ev.id);
            } else {
                tp_book.modify_order(ev.id, ev.price, ev.quantity, trade_buf);
                trades += trade_buf.size();
            }
        }
        double sec = std::chrono::duration<double>(Clock::now() - t0).count();

        FastOrderBook lat_book;
        for (const auto& o : seed_orders) lat_book.add_order(o, trade_buf);
        std::vector<std::int64_t> lats;
        lats.reserve(kNumEvents);
        for (const auto& ev : events) {
            auto s = Clock::now();
            if (ev.kind == EventKind::Add)
                lat_book.add_order(Order{ev.id, ev.side, OrderType::Limit, ev.price, ev.quantity}, trade_buf);
            else if (ev.kind == EventKind::Cancel)
                lat_book.cancel_order(ev.id);
            else
                lat_book.modify_order(ev.id, ev.price, ev.quantity, trade_buf);
            lats.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - s).count());
        }
        r2 = summarize(sec, trades, lats);
    }

    std::cout << "=== Limit Order Book Benchmark (" << kNumEvents << " ops, " << r1.total_trades << " trades) ===\n";
    if (r1.total_trades != r2.total_trades) {
        std::cerr << "WARNING: trade count mismatch! v1=" << r1.total_trades << " v2=" << r2.total_trades << '\n';
    }
    std::cout << std::left << std::setw(22) << "Engine"
              << std::right << std::setw(10) << "M ops/s"
              << std::setw(10) << "Mean(ns)"
              << std::setw(8) << "p50"
              << std::setw(8) << "p95"
              << std::setw(8) << "p99"
              << std::setw(9) << "p99.9"
              << std::setw(10) << "Max(ns)" << '\n';
    std::cout << std::string(85, '-') << '\n';
    print_row("v1 (STL map/list)", r1);
    print_row("v2 (Pool/FlatArray)", r2);
    std::cout << "\nSpeedup: " << std::fixed << std::setprecision(2)
              << (r2.mops_per_sec / r1.mops_per_sec) << "x throughput | "
              << (static_cast<double>(r1.p99_ns) / std::max<std::int64_t>(1, r2.p99_ns)) << "x lower p99 latency\n";
}