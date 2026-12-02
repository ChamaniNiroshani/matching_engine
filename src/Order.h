#pragma once

#include <cstdint>

struct Order {
    std::uint64_t id;
    bool isBuy;
    double price;
    int quantity;
    std::uint64_t timestamp;
};
