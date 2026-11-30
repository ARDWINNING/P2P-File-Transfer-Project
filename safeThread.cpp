#include "safeThread.h"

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
