#pragma once

#include <chrono>
#include <mutex>
#include <functional>
#include <condition_variable>

// Fires two independent periodic callbacks: one every p seconds (preferred neighbours) and one every m seconds (optimistic unchoke). 
// It only schedules the selection logic lives in PeerState and the sending in Connections, so
// Callbacks run on the timer thread with no Timer lock held. 
// When both deadlines are due together, the preferred callback runs first.
class Timer {
public:
    using Clock = std::chrono::steady_clock;

    Timer(Clock::duration PreferredInterval, Clock::duration OptimisticInterval,
        std::function<void()> OnPreferred, std::function<void()> OnOptimistic);

    Timer(const Timer&) = delete;
    Timer& operator=(const Timer&) = delete;

    void run();   // thread body: returns once stop() is called
    void stop();  // safe from any thread, including from inside a callback

private:
    static Clock::time_point nextDeadline(Clock::time_point Deadline, Clock::duration Interval,
        Clock::time_point Now);
    static void fire(const std::function<void()>& Callback, const char* Name);

    Clock::duration PreferredInterval;
    Clock::duration OptimisticInterval;
    std::function<void()> OnPreferred;
    std::function<void()> OnOptimistic;

    std::mutex Mutex;
    std::condition_variable Ready;
    bool Stopping = false;
};
