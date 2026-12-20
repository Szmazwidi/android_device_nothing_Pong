#pragma once
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>

// One pending completion, one worker. invoke() must be called outside vendor lock.
// Produces exactly one invocation attempt for each accepted callback while alive.
class CompletionSlot {
public:
    using Callback = std::function<void()>;
    using Clock = std::chrono::steady_clock;
    CompletionSlot() : worker_([this]{ run(); }) {}
    CompletionSlot(const CompletionSlot&) = delete;
    CompletionSlot& operator=(const CompletionSlot&) = delete;
    ~CompletionSlot() {
        { std::lock_guard<std::mutex> lock(mu_); stopping_ = true; cv_.notify_all(); }
        worker_.join();
    }
    // Call only after vendor accepted a new request. Displaced callback must still be
    // notified; concurrent requests without prior off are undefined in IVibrator.
    Callback replace(std::chrono::milliseconds delay, Callback next) {
        std::lock_guard<std::mutex> lock(mu_);
        auto old = std::exchange(cb_, {});
        cb_ = std::move(next);
        deadline_ = Clock::now() + delay;
        ++generation_;
        cv_.notify_all();
        return old;
    }
    Callback take() {
        return replace(std::chrono::milliseconds(0), {});
    }
    static void invoke(Callback cb) { if (cb) cb(); }
private:
    void run() {
        std::unique_lock<std::mutex> lock(mu_);
        for (;;) {
            cv_.wait(lock, [this]{return stopping_ || bool(cb_);});
            if (stopping_) break;
            const auto generation = generation_;
            const auto deadline = deadline_;
            if (cv_.wait_until(lock, deadline, [this,generation]{return stopping_ || generation_ != generation;})) continue;
            auto cb = std::exchange(cb_, {});
            lock.unlock();
            invoke(std::move(cb));
            lock.lock();
        }
        auto pending = std::exchange(cb_, {});
        lock.unlock();
        invoke(std::move(pending));
    }
    std::mutex mu_;
    std::condition_variable cv_;
    Callback cb_;
    Clock::time_point deadline_{};
    unsigned long long generation_ = 0;
    bool stopping_ = false;
    std::thread worker_; // last: all state initialized before thread starts
};
