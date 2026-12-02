// Fixed version: release/acquire on 'ready' makes the write to sharedData visible to consumer.
#include <atomic>
#include <thread>
#include <iostream>

int sharedData = 0;
std::atomic<bool> ready{false};   // changed: plain bool → atomic<bool>

void producer() {
    sharedData = 42;
    ready.store(true, std::memory_order_release);   // release
}

void consumer() {
    while (!ready.load(std::memory_order_acquire)) { }   // acquire
    std::cout << "sharedData = " << sharedData << '\n';
}

int main() {
    std::thread t1(producer);
    std::thread t2(consumer);
    t1.join();
    t2.join();
}
