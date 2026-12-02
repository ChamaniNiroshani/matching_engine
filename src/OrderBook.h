#pragma once

#include <deque>
#include <functional>
#include <map>
#include "Order.h"

class OrderBook {
public:
    void addOrder(Order order);

private:
    std::map<double, std::deque<Order>, std::greater<double>> bids_; // highest price first
    std::map<double, std::deque<Order>> asks_;                       // lowest price first
};