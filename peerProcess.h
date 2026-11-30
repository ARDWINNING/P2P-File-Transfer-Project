#pragma once

#include "config.h"
#include "logger.h"
#include "fileManager.h"
#include "BitField.h"
#include <functional>
#include <thread>
#include <mutex>
#include <condition_variable>

class SafeThread {
public:
    SafeThread(std::function<void()>, std::function<void()>);
    ~SafeThread();

private:
    std::function<void()> haltingFunction;
    std::thread thread;
};
