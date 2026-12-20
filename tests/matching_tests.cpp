#include "OrderBook.h"

#include <gtest/gtest.h>

#include <iostream>
#include <limits>
#include <sstream>
#include <string>

// Adds an order and returns whatever addOrder printed to std::cout (the trades).
static std::string add(OrderBook& book, Order o) {
    std::ostringstream captured;
    auto* old = std::cout.rdbuf(captured.rdbuf());
    book.addOrder(o);
    std::cout.rdbuf(old);
    return captured.str();
}

// Order fields are {id, isBuy, price, quantity, timestamp}.
// A "probe" is a later order used to find out what is left in the book.

// Rule: orders whose prices do not cross do not trade, and both rest in the book.
TEST(OrderBookTest, NoMatchOrdersRest) {
    OrderBook b;
    EXPECT_EQ(add(b, {1, false, 101, 5, 1}), "");
    EXPECT_EQ(add(b, {2, true, 100, 5, 2}), "");
    // probes: both orders must still be in the book
    EXPECT_EQ(add(b, {3, false, 100, 5, 3}), "TRADE: buy #2, sell #3, qty 5 @ 100\n");
    EXPECT_EQ(add(b, {4, true, 101, 5, 4}), "TRADE: buy #4, sell #1, qty 5 @ 101\n");
}

// Rule: when an incoming buy is only partly filled, the remainder rests.
TEST(OrderBookTest, PartialFillBuyRemainderRests) {
    OrderBook b;
    EXPECT_EQ(add(b, {1, false, 100, 3, 1}), "");
    EXPECT_EQ(add(b, {2, true, 100, 10, 2}), "TRADE: buy #2, sell #1, qty 3 @ 100\n");
    // probe: exactly 7 of #2 must remain, and #1 must be gone
    EXPECT_EQ(add(b, {3, false, 100, 20, 3}), "TRADE: buy #2, sell #3, qty 7 @ 100\n");
    // probe: 13 of #3 must now rest
    EXPECT_EQ(add(b, {4, true, 100, 20, 4}), "TRADE: buy #4, sell #3, qty 13 @ 100\n");
}

// Rule: when an incoming sell is only partly filled, the remainder rests.
TEST(OrderBookTest, PartialFillSellRemainderRests) {
    OrderBook b;
    EXPECT_EQ(add(b, {1, true, 100, 3, 1}), "");
    EXPECT_EQ(add(b, {2, false, 100, 10, 2}), "TRADE: buy #1, sell #2, qty 3 @ 100\n");
    EXPECT_EQ(add(b, {3, true, 100, 20, 3}), "TRADE: buy #3, sell #2, qty 7 @ 100\n");
}

// Rule: at the same price the earlier order fills first, and keeps its place when partly filled.
TEST(OrderBookTest, TimePriorityAtSamePrice) {
    OrderBook b;
    EXPECT_EQ(add(b, {1, false, 100, 5, 1}), "");
    EXPECT_EQ(add(b, {2, false, 100, 5, 2}), "");
    EXPECT_EQ(add(b, {3, true, 100, 3, 3}), "TRADE: buy #3, sell #1, qty 3 @ 100\n");
    // partially filled #1 must keep its place ahead of #2
    EXPECT_EQ(add(b, {4, true, 100, 4, 4}), "TRADE: buy #4, sell #1, qty 2 @ 100\n"
                                            "TRADE: buy #4, sell #2, qty 2 @ 100\n");
}

// Rule: an incoming buy takes the lowest ask levels first.
TEST(OrderBookTest, LowestAskFirst) {
    OrderBook b;
    EXPECT_EQ(add(b, {1, false, 102, 5, 1}), "");
    EXPECT_EQ(add(b, {2, false, 100, 5, 2}), "");
    EXPECT_EQ(add(b, {3, false, 101, 5, 3}), "");
    EXPECT_EQ(add(b, {4, true, 101, 12, 4}), "TRADE: buy #4, sell #2, qty 5 @ 100\n"
                                             "TRADE: buy #4, sell #3, qty 5 @ 101\n");
    // 102 did not cross: 2 of #4 rests @101, #1 still rests @102
    EXPECT_EQ(add(b, {5, false, 101, 2, 5}), "TRADE: buy #4, sell #5, qty 2 @ 101\n");
    EXPECT_EQ(add(b, {6, true, 102, 5, 6}), "TRADE: buy #6, sell #1, qty 5 @ 102\n");
}

// Rule: an incoming sell takes the highest bid levels first.
TEST(OrderBookTest, HighestBidFirst) {
    OrderBook b;
    EXPECT_EQ(add(b, {1, true, 98, 5, 1}), "");
    EXPECT_EQ(add(b, {2, true, 100, 5, 2}), "");
    EXPECT_EQ(add(b, {3, true, 99, 5, 3}), "");
    EXPECT_EQ(add(b, {4, false, 98, 15, 4}), "TRADE: buy #2, sell #4, qty 5 @ 100\n"
                                             "TRADE: buy #3, sell #4, qty 5 @ 99\n"
                                             "TRADE: buy #1, sell #4, qty 5 @ 98\n");
}

// Rule: an order with a bad quantity or price never rests in the book.
TEST(OrderBookTest, InvalidOrdersDoNotRest) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    OrderBook b;
    EXPECT_EQ(add(b, {1, true, 100, 0, 1}), "");
    EXPECT_EQ(add(b, {2, true, 100, -5, 2}), "");
    EXPECT_EQ(add(b, {3, true, 0, 5, 3}), "");
    EXPECT_EQ(add(b, {4, true, -1, 5, 4}), "");
    EXPECT_EQ(add(b, {5, true, nan, 5, 5}), "");
    EXPECT_EQ(add(b, {6, true, inf, 5, 6}), "");
    // probe: no bid may exist
    EXPECT_EQ(add(b, {7, false, 0.01, 100, 7}), "");
}

// Rule: an order with a bad quantity or price never trades.
TEST(OrderBookTest, InvalidOrdersDoNotTrade) {
    OrderBook b;
    EXPECT_EQ(add(b, {1, true, 100, 5, 1}), "");
    EXPECT_EQ(add(b, {2, false, 0, 5, 2}), "");
    EXPECT_EQ(add(b, {3, false, -1, 5, 3}), "");
    EXPECT_EQ(add(b, {4, false, 100, 0, 4}), "");
    EXPECT_EQ(add(b, {5, false, 100, -5, 5}), "");
    // probe: #1 must be untouched
    EXPECT_EQ(add(b, {6, false, 100, 10, 6}), "TRADE: buy #1, sell #6, qty 5 @ 100\n");
}
