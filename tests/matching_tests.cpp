#include "OrderBook.h"
#include <iostream>
#include <limits>
#include <sstream>
#include <string>

static int failures = 0;

// Adds an order, captures what addOrder prints, and compares it exactly.
static void expect(OrderBook& book, Order o, const std::string& expected) {
    std::ostringstream captured;
    auto* old = std::cout.rdbuf(captured.rdbuf());
    book.addOrder(o);
    std::cout.rdbuf(old);

    const bool ok = captured.str() == expected;
    if (!ok) ++failures;
    std::cout << (ok ? "  PASS  " : "  FAIL  ") << (o.isBuy ? "buy #" : "sell #") << o.id
              << " qty " << o.quantity << " @ " << o.price << '\n';
    std::cout << (captured.str().empty() ? "          (no trade)\n" : captured.str());
    if (!ok) std::cout << "        expected:\n" << (expected.empty() ? "(no trade)\n" : expected);
}

int main() {
    std::cout << "Test 1a: no match, buy rests\n";
    {
        OrderBook b;
        expect(b, {1, false, 101, 5, 1}, "");
        expect(b, {2, true, 100, 5, 2}, "");
        // probes: both orders must still be in the book
        expect(b, {3, false, 100, 5, 3}, "TRADE: buy #2, sell #3, qty 5 @ 100\n");
        expect(b, {4, true, 101, 5, 4}, "TRADE: buy #4, sell #1, qty 5 @ 101\n");
    }

    std::cout << "Test 2a: partial fill, incoming buy remainder rests\n";
    {
        OrderBook b;
        expect(b, {1, false, 100, 3, 1}, "");
        expect(b, {2, true, 100, 10, 2}, "TRADE: buy #2, sell #1, qty 3 @ 100\n");
        // probe: exactly 7 of #2 must remain, and #1 must be gone
        expect(b, {3, false, 100, 20, 3}, "TRADE: buy #2, sell #3, qty 7 @ 100\n");
        // probe: 13 of #3 must now rest
        expect(b, {4, true, 100, 20, 4}, "TRADE: buy #4, sell #3, qty 13 @ 100\n");
    }

    std::cout << "Test 2b: partial fill, incoming sell remainder rests\n";
    {
        OrderBook b;
        expect(b, {1, true, 100, 3, 1}, "");
        expect(b, {2, false, 100, 10, 2}, "TRADE: buy #1, sell #2, qty 3 @ 100\n");
        expect(b, {3, true, 100, 20, 3}, "TRADE: buy #3, sell #2, qty 7 @ 100\n");
    }

    std::cout << "Test 3: time priority at the same price\n";
    {
        OrderBook b;
        expect(b, {1, false, 100, 5, 1}, "");
        expect(b, {2, false, 100, 5, 2}, "");
        expect(b, {3, true, 100, 3, 3}, "TRADE: buy #3, sell #1, qty 3 @ 100\n");
        // partially filled #1 must keep its place ahead of #2
        expect(b, {4, true, 100, 4, 4}, "TRADE: buy #4, sell #1, qty 2 @ 100\n"
                                        "TRADE: buy #4, sell #2, qty 2 @ 100\n");
    }

    std::cout << "Test 4a: multiple ask levels, lowest first\n";
    {
        OrderBook b;
        expect(b, {1, false, 102, 5, 1}, "");
        expect(b, {2, false, 100, 5, 2}, "");
        expect(b, {3, false, 101, 5, 3}, "");
        expect(b, {4, true, 101, 12, 4}, "TRADE: buy #4, sell #2, qty 5 @ 100\n"
                                         "TRADE: buy #4, sell #3, qty 5 @ 101\n");
        // 102 did not cross: 2 of #4 rests @101, #1 still rests @102
        expect(b, {5, false, 101, 2, 5}, "TRADE: buy #4, sell #5, qty 2 @ 101\n");
        expect(b, {6, true, 102, 5, 6}, "TRADE: buy #6, sell #1, qty 5 @ 102\n");
    }

    std::cout << "Test 4b: multiple bid levels, highest first\n";
    {
        OrderBook b;
        expect(b, {1, true, 98, 5, 1}, "");
        expect(b, {2, true, 100, 5, 2}, "");
        expect(b, {3, true, 99, 5, 3}, "");
        expect(b, {4, false, 98, 15, 4}, "TRADE: buy #2, sell #4, qty 5 @ 100\n"
                                         "TRADE: buy #3, sell #4, qty 5 @ 99\n"
                                         "TRADE: buy #1, sell #4, qty 5 @ 98\n");
    }

    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    std::cout << "Test 5a: invalid orders do not rest\n";
    {
        OrderBook b;
        expect(b, {1, true, 100, 0, 1}, "");
        expect(b, {2, true, 100, -5, 2}, "");
        expect(b, {3, true, 0, 5, 3}, "");
        expect(b, {4, true, -1, 5, 4}, "");
        expect(b, {5, true, nan, 5, 5}, "");
        expect(b, {6, true, inf, 5, 6}, "");
        // probe: no bid may exist
        expect(b, {7, false, 0.01, 100, 7}, "");
    }

    std::cout << "Test 5b: invalid orders do not trade\n";
    {
        OrderBook b;
        expect(b, {1, true, 100, 5, 1}, "");
        expect(b, {2, false, 0, 5, 2}, "");
        expect(b, {3, false, -1, 5, 3}, "");
        expect(b, {4, false, 100, 0, 4}, "");
        expect(b, {5, false, 100, -5, 5}, "");
        // probe: #1 must be untouched
        expect(b, {6, false, 100, 10, 6}, "TRADE: buy #1, sell #6, qty 5 @ 100\n");
    }

    std::cout << "\nfailures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
