CXX = clang++
CXXFLAGS = -std=c++20 -Iinclude -Wall -Wextra -Wpedantic -fsanitize=address,undefined
SRCS = src/order_book.cpp src/main.cpp

run:
	$(CXX) $(CXXFLAGS) $(SRCS) -o orderbook
	./orderbook

clean:
	rm -f orderbook