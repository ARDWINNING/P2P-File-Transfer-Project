#pragma once

#include <thread>
#include <functional>

class SafeThread {
public:
    SafeThread(std::function<void()> Start, std::function<void()> Stop);
    ~SafeThread();

    SafeThread(SafeThread&&) noexcept = default;
    SafeThread& operator=(SafeThread&&) = delete;
    SafeThread(const SafeThread&) = delete;
    SafeThread& operator=(const SafeThread&) = delete;

private:
    std::function<void()> haltingFunction;
    std::thread thread;
};
