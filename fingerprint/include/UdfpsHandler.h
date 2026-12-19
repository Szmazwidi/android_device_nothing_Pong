/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

class UdfpsHandler {
public:
    UdfpsHandler(std::string readyPath, std::function<void(bool)> setFingerDown);
    ~UdfpsHandler();

    void onPointerDown(int32_t pointerId, bool waitForIllumination);
    void onPointerUp(int32_t pointerId);
    void onUiReady();
    void onFingerUp();

private:
    void run();
    void clearPointerLocked();

    const std::string mReadyPath;
    const std::function<void(bool)> mSetFingerDown;
    std::mutex mMutex;
    std::condition_variable mCondition;
    bool mStopped = false;
    std::optional<int32_t> mActivePointer;
    bool mWaitForIllumination = false;
    bool mFingerDown = false;
    bool mPending = false;
    uint64_t mRequestId = 0;
    std::thread mThread;
};
