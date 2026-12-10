#include "../include/order_book.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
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

int main() {
    constexpr std::size_t kWarmupOrders = 5000;
    constexpr std::size_t kNumEvents    = 250000;
    constexpr Price       kStartMid     = 100000;

    // Helper to build a fresh book pre-seeded with 5,000 resting orders
    auto make_seeded_book = [&]() {
        OrderBook b;
        std::mt19937_64 rng(99);
        std::uniform_int_distribution<Price> depth(1, 50);
        std::uniform_int_distribution<Quantity> qty(10, 500);
        for (std::size_t i = 1; i <= kWarmupOrders; ++i) {
            Side side = (i % 2 == 0) ? Side::Buy : Side::Sell;
            Price p = (side == Side::Buy) ? (kStartMid - depth(rng)) : (kStartMid + depth(rng));
            b.add_order(Order{i, side, OrderType::Limit, p, qty(rng)});
        }
        return b;
    };

    // 1. Pre-generate realistic near-BBO workload (52% Add, 36% Cancel, 12% Modify)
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

    // 2. Measure bulk throughput (no per-op clock overhead)
    OrderBook tp_book = make_seeded_book();
    std::size_t total_trades = 0;
    auto t_start = Clock::now();
    for (const auto& ev : events) {
        if (ev.kind == EventKind::Add)
            total_trades += tp_book.add_order(Order{ev.id, ev.side, OrderType::Limit, ev.price, ev.quantity}).size();
        else if (ev.kind == EventKind::Cancel)
            tp_book.cancel_order(ev.id);
        else
            total_trades += tp_book.modify_order(ev.id, ev.price, ev.quantity).size();
    }
    auto t_end = Clock::now();
    double sec = std::chrono::duration<double>(t_end - t_start).count();

    // 3. Measure per-operation latency distribution (ns)
    OrderBook lat_book = make_seeded_book();
    std::vector<std::int64_t> latencies;
    latencies.reserve(kNumEvents);

    for (const auto& ev : events) {
        auto t0 = Clock::now();
        if (ev.kind == EventKind::Add)
            lat_book.add_order(Order{ev.id, ev.side, OrderType::Limit, ev.price, ev.quantity});
        else if (ev.kind == EventKind::Cancel)
            lat_book.cancel_order(ev.id);
        else
            lat_book.modify_order(ev.id, ev.price, ev.quantity);
        auto t1 = Clock::now();
        latencies.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
    }

    std::sort(latencies.begin(), latencies.end());
    auto pct = [&](double p) {
        return latencies[static_cast<std::size_t>(p * static_cast<double>(latencies.size() - 1))];
    };
    double mean = std::accumulate(latencies.begin(), latencies.end(), 0.0) / static_cast<double>(latencies.size());

    std::cout << "=== OrderBook v1 (STL) Benchmark (" << kNumEvents << " ops) ===\n";
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Throughput: " << (static_cast<double>(kNumEvents) / sec / 1e6) << " M ops/sec ("
              << sec << " s, " << total_trades << " trades)\n";
    std::cout << "Latency(ns): mean=" << mean
              << " | p50=" << pct(0.50)
              << " | p95=" << pct(0.95)
              << " | p99=" << pct(0.99)
              << " | p99.9=" << pct(0.999)
              << " | max=" << latencies.back() << '\n';
}