#include "safeThread.h"
#include <iostream>

SafeThread::SafeThread(std::function<void()> Start, std::function<void()> Stop)
    : haltingFunction(std::move(Stop)), thread(std::move(Start)) {}

SafeThread::~SafeThread() {
    if (thread.joinable()) {
        if (haltingFunction) {
            haltingFunction();
        }
        thread.join();
    }
}

OnExit::OnExit(std::function<void()> F) : Func(std::move(F)) {}

OnExit::~OnExit() {
    if (!Func) {
        return;
    }
    try {
        Func();
    } catch (const std::exception& e) {
        std::cerr << "OnExit: " << e.what() << '\n';
    } catch (...) {
        std::cerr << "OnExit: unknown exception\n";
    }
}

