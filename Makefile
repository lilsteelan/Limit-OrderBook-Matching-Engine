CXX = clang++
CXXFLAGS_COMMON = -std=c++20 -Iinclude -Wall -Wextra -Wpedantic
CXXFLAGS_DEBUG  = $(CXXFLAGS_COMMON) -O1 -g -fsanitize=address,undefined
CXXFLAGS_BENCH  = $(CXXFLAGS_COMMON) -O3 -DNDEBUG

test:
	$(CXX) $(CXXFLAGS_DEBUG) src/order_book.cpp tests/order_book_test.cpp -o orderbook_tests
	./orderbook_tests

bench:
	$(CXX) $(CXXFLAGS_BENCH) src/order_book.cpp benchmarks/order_book_bench.cpp -o orderbook_bench
	./orderbook_bench

clean:
	rm -f orderbook orderbook_tests orderbook_bench