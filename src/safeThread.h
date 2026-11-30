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

class OnExit { 
// Manipulating RAII so that I can gracefully destruct potentially errored threads 
// in the correct order, this class only exists to hold either a destructor or other 
// code that can handle unexpected errors
public:
    [[nodiscard]] explicit OnExit(std::function<void()> F);
    ~OnExit();

    OnExit(const OnExit&) = delete;
    OnExit& operator=(const OnExit&) = delete;

private:
    std::function<void()> Func;
};
