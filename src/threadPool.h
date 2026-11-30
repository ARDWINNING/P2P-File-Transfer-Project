#pragma once

#include "safeThread.h"
#include <mutex>
#include <queue>
#include <vector>
#include <cstddef>
#include <functional>
#include <condition_variable>

class ThreadPool {
public:
    explicit ThreadPool(size_t Size);

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    bool submit(std::function<void()> Job);
    void join();

private:
    void worker();
    void stop();

    std::queue<std::function<void()>> Queue;
    std::mutex Mutex;
    std::condition_variable Ready;
    bool Stopping = false;
    std::vector<SafeThread> Workers;
};


