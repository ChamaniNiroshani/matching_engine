#include "OrderBook.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <utility>

void OrderBook::addOrder(Order order) {
    // isfinite also rejects NaN, which "price <= 0" lets through and which would break map ordering.
    if (order.quantity <= 0 || !std::isfinite(order.price) || order.price <= 0) {
        std::cerr << "REJECTED: order #" << order.id << ", qty " << order.quantity
                  << " @ " << order.price << '\n';
        return;
    }

    // Generic lambda because bids_ and asks_ are different types (different comparators).
    auto match = [&order](auto& oppositeBook, auto crosses) {
        while (order.quantity > 0 && !oppositeBook.empty()) {
            // Step 2: best price on the opposite side.
            auto bestLevel = oppositeBook.begin();
            const double bestPrice = bestLevel->first;

            // Step 3: stop if the prices don't cross.
            if (!crosses(bestPrice)) {
                break;
            }

            // Step 4: trade with the oldest order at this price.
            auto& queue = bestLevel->second;
            Order& resting = queue.front();
            const int tradeQuantity = std::min(order.quantity, resting.quantity);

            const auto buyId = order.isBuy ? order.id : resting.id;
            const auto sellId = order.isBuy ? resting.id : order.id;
            std::cout << "TRADE: buy #" << buyId << ", sell #" << sellId
                      << ", qty " << tradeQuantity << " @ " << bestPrice << '\n';

            order.quantity -= tradeQuantity;
            resting.quantity -= tradeQuantity;

            // Step 5: remove a filled order, and the price level if it is now empty.
            if (resting.quantity == 0) {
                queue.pop_front(); // 'resting' is invalid after this line
                if (queue.empty()) {
                    oppositeBook.erase(bestLevel);
                }
            }
        } // Step 6: repeat while quantity remains.
    };

    // Step 1: match against the opposite side.
    if (order.isBuy) {
        match(asks_, [&order](double bestAsk) { return order.price >= bestAsk; });
    } else {
        match(bids_, [&order](double bestBid) { return order.price <= bestBid; });
    }

    // Step 7: rest whatever is left on its own side.
    if (order.quantity > 0) {
        if (order.isBuy) {
            bids_[order.price].push_back(std::move(order));
        } else {
            asks_[order.price].push_back(std::move(order));
        }
    }
}
