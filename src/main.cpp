#include "Order.h"

#include "OrderBook.h"

int main() {
    OrderBook book;
    book.addOrder({1, false, 100.0, 5, 1}); // sell 5 @ 100
    book.addOrder({2, true, 101.0, 3, 2});  // buy 3 @ 101
    return 0;
}