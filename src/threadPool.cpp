#include "threadPool.h"
#include <cstddef>
#include <iostream>
#include <stdexcept>

ThreadPool::ThreadPool(size_t Size) {
    if (Size == 0) {
        throw std::invalid_argument("ThreadPool size is zero");
    }
    Workers.reserve(Size);
    for(size_t i = 0; i < Size; i++) {
        Workers.emplace_back([this] { worker(); }, [this] { stop(); });
    }
}

void ThreadPool::worker() {
    std::unique_lock<std::mutex> lock(Mutex);
    
    while (true) {
        Ready.wait(lock, [this] { return !Queue.empty() || Stopping; });
        if (Queue.empty() && Stopping) {
            break;
        }
        std::function<void()> Job = std::move(Queue.front());
        Queue.pop();
        lock.unlock();
        try {
            Job();
        } catch (const std::exception& e) {
            std::cerr << "ThreadPool job: " << e.what() << '\n';
        } catch (...) {
            std::cerr << "ThreadPool job: unknown exception\n";
        }
        lock.lock();
    }
}

void ThreadPool::stop() {
    {
        std::lock_guard<std::mutex> lock(Mutex);
        Stopping = true;
    }
    Ready.notify_all();
}

bool ThreadPool::submit(std::function<void()> J) {
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (Stopping) {
            return false;
        }
        Queue.push(std::move(J));
    }
    Ready.notify_all();
    return true;
}

void ThreadPool::join() {
    Workers.clear();
}

