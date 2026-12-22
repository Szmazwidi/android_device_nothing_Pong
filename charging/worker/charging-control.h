#pragma once

#include <aidl/android/hardware/health/IHealth.h>
#include <aidl/android/hardware/health/IHealthInfoCallback.h>
#include <aidl/android/hardware/health/BnHealthInfoCallback.h>
#include <chrono>
#include <condition_variable>
#include <optional>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

using aidl::android::hardware::health::BatteryStatus;
using aidl::android::hardware::health::HealthInfo;
using aidl::android::hardware::health::IHealth;
using aidl::android::hardware::health::BnHealthInfoCallback;
using std::shared_ptr;
using std::string;

class ChargeStatusListener : public BnHealthInfoCallback {
public:
    ~ChargeStatusListener() override;
    ndk::ScopedAStatus healthInfoChanged(const HealthInfo& info) override;

private:
    void limitCharge();
    enum class Result { Poll, Unsupported };
    Result updateLimit(uint64_t epoch);
    bool current(uint64_t epoch);

    // Worker-only pacing state. A matching readback is not proof of PMIC enforcement.
    struct RetryState {
        uint64_t epoch;
        int input;
        int previous;
        int target;
        unsigned attempts;
        std::chrono::steady_clock::time_point notBefore;
    };
    std::optional<RetryState> retry;

    std::mutex stateMutex;
    std::condition_variable stateChanged;
    std::thread worker;
    BatteryStatus mStatus = BatteryStatus::UNKNOWN;
    unsigned chargerMask = 0;
    bool invalidSample = false;  // worker only; report once per invalid streak
    bool stopping = false;
    uint64_t generation = 0;
};
