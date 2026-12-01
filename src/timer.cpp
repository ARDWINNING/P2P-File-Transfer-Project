#include "timer.h"
#include <algorithm>
#include <exception>
#include <iostream>
#include <stdexcept>

Timer::Timer(Clock::duration PreferredInterval, Clock::duration OptimisticInterval,
    std::function<void()> OnPreferred, std::function<void()> OnOptimistic)
    : PreferredInterval(PreferredInterval), OptimisticInterval(OptimisticInterval),
      OnPreferred(std::move(OnPreferred)), OnOptimistic(std::move(OnOptimistic)) {
    if (PreferredInterval <= Clock::duration::zero() || OptimisticInterval <= Clock::duration::zero()) {
        throw std::invalid_argument("Timer intervals must be positive");
    }
    if (!this->OnPreferred || !this->OnOptimistic) {
        throw std::invalid_argument("Timer callbacks must be set");
    }
}

void Timer::run() {
    Clock::time_point Start = Clock::now();
    Clock::time_point NextPreferred = Start + PreferredInterval;
    Clock::time_point NextOptimistic = Start + OptimisticInterval;

    std::unique_lock<std::mutex> lock(Mutex);

    while (true) {
        // Returns true only when stop() was called; false means the deadline passed
        if (Ready.wait_until(lock, std::min(NextPreferred, NextOptimistic), [this] { return Stopping; })) {
            break;
        }

        lock.unlock(); // Never hold the Timer lock while calling into PeerState/Connections

        Clock::time_point Now = Clock::now();
        bool PreferredDue = Now >= NextPreferred;
        bool OptimisticDue = Now >= NextOptimistic;

        if (PreferredDue) {
            fire(OnPreferred, "preferred");
            NextPreferred = nextDeadline(NextPreferred, PreferredInterval, Clock::now());
        }
        if (OptimisticDue) {
            fire(OnOptimistic, "optimistic");
            NextOptimistic = nextDeadline(NextOptimistic, OptimisticInterval, Clock::now());
        }

        lock.lock(); // Needs to be held for wait
    }
}

void Timer::stop() {
    {
        std::lock_guard<std::mutex> lock(Mutex);
        Stopping = true;
    }
    Ready.notify_one(); // Wake run() early instead of waiting out the interval
}

// Advance on the fixed schedule so intervals don't drift. If a slow callback made
// us miss one or more slots, skip to the next future slot rather than firing a burst.
Timer::Clock::time_point Timer::nextDeadline(Clock::time_point Deadline, Clock::duration Interval,
    Clock::time_point Now) {
    Deadline += Interval;
    if (Deadline <= Now) {
        Deadline += ((Now - Deadline) / Interval + 1) * Interval;
    }
    return Deadline;
}

void Timer::fire(const std::function<void()>& Callback, const char* Name) {
    try {
        Callback();
    } catch (const std::exception& e) {
        std::cerr << "Timer " << Name << ": " << e.what() << '\n';
    } catch (...) {
        std::cerr << "Timer " << Name << ": unknown exception\n";
    }
}
