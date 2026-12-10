# C++20 Limit Order Book & Matching Engine

A deterministic C++20 limit order book comparing a standard STL reference engine (`v1`) against a cache-friendly, zero-allocation low-latency engine (`v2`).

## Supported Exchange Mechanics
- **Price-time priority (FIFO)** matching with maker-price execution (price improvement) and multi-level book sweeps
- **Fixed-point integer ticks (`int64_t`)** — avoids floating-point rounding errors
- **Order types:** `Limit`, `Market`, `ImmediateOrCancel (IOC)`, `FillOrKill (FOK)`
- **Order lifecycle:** `add_order`, `O(1)` `cancel_order`, and `modify_order` (preserves queue priority on same-price quantity reduction; loses priority on price change or quantity increase)

## Architecture: v1 vs. v2

| Component | v1 (`OrderBook` — Reference) | v2 (`FastOrderBook` — Optimized) |
| :--- | :--- | :--- |
| Price levels | `std::map` (`O(log P)`, heap tree nodes) | Contiguous tick-indexed array (`O(1)` subtraction) |
| FIFO queues | `std::list<Order>` (per-order `malloc`/`free`) | Pre-allocated object pool + intrusive doubly-linked list (`uint32_t` indices) |
| Order lookup | `std::unordered_map` (hashing + rehash spikes) | Direct array indexed by dense `OrderId` (`O(1)`, zero rehashes) |
| Trade output | Allocates `std::vector<Trade>` per call | Reusable caller-owned buffer (zero hot-path allocations) |

## Benchmark Results
250,000 realistic near-BBO operations (52% Add, 36% Cancel, 12% Modify; 99,801 trades), compiled with Apple Clang (`-std=c++20 -O3 -DNDEBUG`) on Apple Silicon:

| Engine | Throughput | Mean (ns) | p95 (ns) | p99 (ns) | p99.9 (ns) | Max (ns) |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| **v1 (STL `map`/`list`)** | 12.39 M ops/s | 64.5 | 167 | 291 | 417 | 53,041 |
| **v2 (Pool + Flat Array)** | **69.59 M ops/s** | **17.3** | **42** | **42** | **208** | **9,625** |

*(Note: macOS Apple Silicon `steady_clock` ticks at 24 MHz / 41.67 ns resolution; mean latency per op is 17.3 ns, ~14.4 ns from bulk throughput.)*

## Correctness & Testing
- Unit tests covering FIFO priority, multi-level sweeps, partial fills, `IOC`/`FOK`/`Market`, middle-of-queue cancels, and modify queue-priority rules
- **50,000-op randomized invariant fuzzer** verifying uncrossed book, no empty ghost levels, and index consistency
- **50,000-op differential test** asserting 100% identical trades and BBO states between `v1` and `v2` under `ASan`/`UBSan`

## To Build & Run
```bash
make test   # Builds with ASan/UBSan & runs unit tests, fuzzer, and differential test
make bench  # Runs the v1 vs. v2 benchmark
```