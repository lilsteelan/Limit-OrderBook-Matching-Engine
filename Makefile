CXX = clang++
CXXFLAGS_COMMON = -std=c++20 -Iinclude -Wall -Wextra -Wpedantic
CXXFLAGS_DEBUG  = $(CXXFLAGS_COMMON) -O1 -g -fsanitize=address,undefined
CXXFLAGS_BENCH  = $(CXXFLAGS_COMMON) -O3 -DNDEBUG
LIB_SRCS        = src/order_book.cpp src/fast_order_book.cpp

test:
	$(CXX) $(CXXFLAGS_DEBUG) $(LIB_SRCS) tests/order_book_test.cpp -o orderbook_tests
	./orderbook_tests

bench:
	$(CXX) $(CXXFLAGS_BENCH) $(LIB_SRCS) benchmarks/order_book_bench.cpp -o orderbook_bench
	./orderbook_bench

clean:
	rm -f orderbook orderbook_tests orderbook_bench