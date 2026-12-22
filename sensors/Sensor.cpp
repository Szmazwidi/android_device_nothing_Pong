/*
 * Copyright (C) 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "Sensor.h"

#include <hardware/sensors.h>
#include <log/log.h>
#include <utils/SystemClock.h>

#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace {

constexpr char kFingerState[] = "/sys/devices/platform/goodix_ts.0/fp_state";
constexpr char kSingleTap[] = "/sys/devices/platform/goodix_ts.0/single_tap";

// Inclusive touch axes from goodix,panel-max-x and goodix,panel-max-y on Pong.
constexpr unsigned int kSingleTapMaxX = 1080;
constexpr unsigned int kSingleTapMaxY = 2412;

static void wakePoll(int fd) {
    if (fd < 0) return;
    const char value = '1';
    ssize_t rc;
    do { rc = write(fd, &value, sizeof(value)); } while (rc < 0 && errno == EINTR);
    // EAGAIN means a previous notification is already pending.
    if (rc < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
        ALOGE("failed to wake sensor poll: %d", errno);
}

static void drainPoll(int fd) {
    char buffer[128];
    for (;;) {
        const ssize_t rc = read(fd, buffer, sizeof(buffer));
        if (rc > 0 || (rc < 0 && errno == EINTR)) continue;
        return;
    }
}

static void closePollFds(int* wakePipe, int& pollFd) {
    for (int i = 0; i < 2; ++i) {
        if (wakePipe[i] >= 0) close(wakePipe[i]);
        wakePipe[i] = -1;
    }
    if (pollFd >= 0) close(pollFd);
    pollFd = -1;
}

static bool readBool(int fd) {
    char c;
    int rc;

    rc = lseek(fd, 0, SEEK_SET);
    if (rc) {
        ALOGE("failed to seek fd, err: %d", rc);
        return false;
    }

    rc = TEMP_FAILURE_RETRY(read(fd, &c, sizeof(char)));
    if (rc != 1) {
        ALOGE("failed to read bool from fd, err: %d", rc);
        return false;
    }

    return c == '1';
}

static bool parseFpState(const char* buffer, int& screenX, int& screenY) {
    long values[3];
    const char* cursor = buffer;
    for (int i = 0; i < 3; ++i) {
        char* end = nullptr;
        errno = 0;
        values[i] = std::strtol(cursor, &end, 10);
        if (errno != 0 || end == cursor || values[i] < 0 || values[i] > 65535)
            return false;
        if (i < 2) {
            if (*end != ',') return false;
            cursor = end + 1;
        } else {
            if (*end == '\n') ++end;
            if (*end != '\0' || values[i] > 1) return false;
        }
    }
    if (values[2] != 1) return false;
    screenX = static_cast<int>(values[0]);
    screenY = static_cast<int>(values[1]);
    return true;
}

static bool readFpState(int fd, int& screenX, int& screenY) {
    char buffer[512];
    const off_t offset = lseek(fd, 0, SEEK_SET);
    if (offset != 0) {
        ALOGE("failed to seek fp state");
        return false;
    }
    const ssize_t count = read(fd, buffer, sizeof(buffer) - 1);
    if (count <= 0 || count == static_cast<ssize_t>(sizeof(buffer) - 1) ||
        std::memchr(buffer, '\0', static_cast<size_t>(count))) {
        ALOGE("failed to read complete fp state");
        return false;
    }
    buffer[count] = '\0';
    return parseFpState(buffer, screenX, screenY);
}

}  // anonymous namespace

namespace android {
namespace hardware {
namespace sensors {
namespace V2_1 {
namespace subhal {
namespace implementation {

using ::android::hardware::sensors::V1_0::MetaDataEventType;
using ::android::hardware::sensors::V1_0::OperationMode;
using ::android::hardware::sensors::V1_0::Result;
using ::android::hardware::sensors::V1_0::SensorFlagBits;
using ::android::hardware::sensors::V1_0::SensorStatus;
using ::android::hardware::sensors::V2_1::Event;
using ::android::hardware::sensors::V2_1::SensorInfo;
using ::android::hardware::sensors::V2_1::SensorType;

Sensor::Sensor(int32_t sensorHandle, ISensorsEventCallback* callback)
    : mIsEnabled(false),
      mSamplingPeriodNs(0),
      mLastSampleTimeNs(0),
      mCallback(callback),
      mMode(OperationMode::NORMAL) {
    mSensorInfo.sensorHandle = sensorHandle;
    mSensorInfo.vendor = "The LineageOS Project";
    mSensorInfo.version = 1;
    constexpr float kDefaultMaxDelayUs = 1000 * 1000;
    mSensorInfo.maxDelay = kDefaultMaxDelayUs;
    mSensorInfo.fifoReservedEventCount = 0;
    mSensorInfo.fifoMaxEventCount = 0;
    mSensorInfo.requiredPermission = "";
    mSensorInfo.flags = 0;
    // Concrete subclasses start their worker after all poll resources exist.
}

Sensor::~Sensor() {
    stopAndJoin(-1);
}

// Called at construction or with mRunMutex held on an explicit enable.
// A failed start must leave no descriptors behind. Keep the handle stable so
// the framework can retry it without rebuilding the static sensor list.
void Sensor::startPollWorker(const char* node, pollfd (&polls)[2], int (&wakePipe)[2],
                             int& sensorFd) {
    mStopThread = true;
    if (pipe2(wakePipe, O_NONBLOCK | O_CLOEXEC) < 0) {
        ALOGE("Cannot create wake pipe for %s (%d)", node, errno);
        return;
    }
    sensorFd = open(node, O_RDONLY | O_CLOEXEC);
    if (sensorFd < 0) {
        const int error = errno;
        closePollFds(wakePipe, sensorFd);
        ALOGE("Cannot open %s (%d)", node, error);
        return;
    }
    polls[0] = {.fd = wakePipe[0], .events = POLLIN};
    polls[1] = {.fd = sensorFd, .events = POLLERR | POLLPRI};
    mStopThread = false;
    mRunThread = std::thread(startThread, this);
}

void Sensor::stopAndJoin(int wakeFd) {
    {
        std::unique_lock<std::mutex> lock(mRunMutex);
        mStopThread = true;
        mIsEnabled = false;
        ++mPollGeneration;
        mWaitCV.notify_all();
        wakePoll(wakeFd);
    }
    // Worker may need mRunMutex after poll returns. Never join under it.
    if (mRunThread.joinable()) mRunThread.join();
}

const SensorInfo& Sensor::getSensorInfo() const {
    return mSensorInfo;
}

void Sensor::batch(int32_t samplingPeriodNs) {
    samplingPeriodNs =
            std::clamp(samplingPeriodNs, mSensorInfo.minDelay * 1000, mSensorInfo.maxDelay * 1000);

    if (mSamplingPeriodNs != samplingPeriodNs) {
        mSamplingPeriodNs = samplingPeriodNs;
        // Wake up the 'run' thread to check if a new event should be generated now
        mWaitCV.notify_all();
    }
}

void Sensor::activate(bool enable) {
    std::lock_guard<std::mutex> lock(mRunMutex);
    if (mIsEnabled != enable) {
        mIsEnabled = enable;
        mWaitCV.notify_all();
    }
}

Result Sensor::flush() {
    // Only generate a flush complete event if the sensor is enabled and if the sensor is not a
    // one-shot sensor.
    if (!mIsEnabled) {
        return Result::BAD_VALUE;
    }

    // Note: If a sensor supports batching, write all of the currently batched events for the sensor
    // to the Event FMQ prior to writing the flush complete event.
    Event ev;
    ev.sensorHandle = mSensorInfo.sensorHandle;
    ev.sensorType = SensorType::META_DATA;
    ev.u.meta.what = MetaDataEventType::META_DATA_FLUSH_COMPLETE;
    std::vector<Event> evs{ev};
    mCallback->postEvents(evs, isWakeUpSensor());

    return Result::OK;
}

void Sensor::startThread(Sensor* sensor) {
    sensor->run();
}

void Sensor::run() {
    std::unique_lock<std::mutex> runLock(mRunMutex);
    constexpr int64_t kNanosecondsInSeconds = 1000 * 1000 * 1000;

    while (!mStopThread) {
        if (!mIsEnabled || mMode == OperationMode::DATA_INJECTION) {
            mWaitCV.wait(runLock, [&] {
                return ((mIsEnabled && mMode == OperationMode::NORMAL) || mStopThread);
            });
        } else {
            timespec curTime;
            clock_gettime(CLOCK_REALTIME, &curTime);
            int64_t now = (curTime.tv_sec * kNanosecondsInSeconds) + curTime.tv_nsec;
            int64_t nextSampleTime = mLastSampleTimeNs + mSamplingPeriodNs;

            if (now >= nextSampleTime) {
                mLastSampleTimeNs = now;
                nextSampleTime = mLastSampleTimeNs + mSamplingPeriodNs;
                mCallback->postEvents(readEvents(), isWakeUpSensor());
            }

            mWaitCV.wait_for(runLock, std::chrono::nanoseconds(nextSampleTime - now));
        }
    }
}

bool Sensor::isWakeUpSensor() {
    return mSensorInfo.flags & static_cast<uint32_t>(SensorFlagBits::WAKE_UP);
}

std::vector<Event> Sensor::readEvents() {
    std::vector<Event> events;
    Event event;
    event.sensorHandle = mSensorInfo.sensorHandle;
    event.sensorType = mSensorInfo.type;
    event.timestamp = ::android::elapsedRealtimeNano();
    event.u.vec3.x = 0;
    event.u.vec3.y = 0;
    event.u.vec3.z = 0;
    event.u.vec3.status = SensorStatus::ACCURACY_HIGH;
    events.push_back(event);
    return events;
}

void Sensor::setOperationMode(OperationMode mode) {
    std::lock_guard<std::mutex> lock(mRunMutex);
    if (mMode != mode) {
        mMode = mode;
        mWaitCV.notify_all();
    }
}

bool Sensor::supportsDataInjection() const {
    return mSensorInfo.flags & static_cast<uint32_t>(SensorFlagBits::DATA_INJECTION);
}

Result Sensor::injectEvent(const Event& event) {
    Result result = Result::OK;
    if (event.sensorType == SensorType::ADDITIONAL_INFO) {
        // When in OperationMode::NORMAL, SensorType::ADDITIONAL_INFO is used to push operation
        // environment data into the device.
    } else if (!supportsDataInjection()) {
        result = Result::INVALID_OPERATION;
    } else if (mMode == OperationMode::DATA_INJECTION) {
        mCallback->postEvents(std::vector<Event>{event}, isWakeUpSensor());
    } else {
        result = Result::BAD_VALUE;
    }
    return result;
}

OneShotSensor::OneShotSensor(int32_t sensorHandle, ISensorsEventCallback* callback)
    : Sensor(sensorHandle, callback) {
    mSensorInfo.minDelay = -1;
    mSensorInfo.maxDelay = 0;
    mSensorInfo.flags |= SensorFlagBits::ONE_SHOT_MODE;
}

UdfpsSensor::UdfpsSensor(int32_t sensorHandle, ISensorsEventCallback* callback)
    : OneShotSensor(sensorHandle, callback) {
    mSensorInfo.name = "UDFPS Sensor";
    mSensorInfo.type =
            static_cast<SensorType>(static_cast<int32_t>(SensorType::DEVICE_PRIVATE_BASE) + 1);
    mSensorInfo.typeAsString = "org.lineageos.sensor.udfps";
    mSensorInfo.maxRange = 2048.0f;
    mSensorInfo.resolution = 1.0f;
    mSensorInfo.power = 0;
    mSensorInfo.flags |= SensorFlagBits::WAKE_UP;

    startPollWorker(kFingerState, mPolls, mWaitPipeFd, mPollFd);
}

UdfpsSensor::~UdfpsSensor() {
    stopAndJoin(mWaitPipeFd[1]);
    closePollFds(mWaitPipeFd, mPollFd);
}

void UdfpsSensor::activate(bool enable) {
    std::lock_guard<std::mutex> lock(mRunMutex);
    if (enable && !mRunThread.joinable()) {
        startPollWorker(kFingerState, mPolls, mWaitPipeFd, mPollFd);
    }

    if (!mStopThread && mIsEnabled != enable) {
        mIsEnabled = enable;
        ++mPollGeneration;
        interruptPoll();
        mWaitCV.notify_all();
    }
}

void UdfpsSensor::setOperationMode(OperationMode mode) {
    std::lock_guard<std::mutex> lock(mRunMutex);
    if (mMode != mode) {
        mMode = mode;
        ++mPollGeneration;
        interruptPoll();
        mWaitCV.notify_all();
    }
}

void UdfpsSensor::run() {
    std::unique_lock<std::mutex> runLock(mRunMutex);

    while (!mStopThread) {
        if (!mIsEnabled || mMode == OperationMode::DATA_INJECTION) {
            mWaitCV.wait(runLock, [&] {
                return ((mIsEnabled && mMode == OperationMode::NORMAL) || mStopThread);
            });
        } else {
            // Drain stale notifications before taking the generation snapshot.
            drainPoll(mWaitPipeFd[0]);
            const uint64_t generation = mPollGeneration;
            runLock.unlock();
            const int rc = poll(mPolls, 2, -1);
            const int pollError = errno;
            runLock.lock();

            if (mStopThread) break;
            if (rc < 0) {
                if (pollError == EINTR) continue;
                ALOGE("failed to poll: %d", pollError);
                mStopThread = true;
                continue;
            }
            if ((mPolls[0].revents & (POLLERR | POLLHUP | POLLNVAL)) ||
                (mPolls[1].revents & (POLLHUP | POLLNVAL))) {
                ALOGE("sensor poll descriptor failed");
                mStopThread = true;
                continue;
            }
            if (mPolls[0].revents & POLLIN) drainPoll(mWaitPipeFd[0]);
            // A disable/re-enable or mode switch may happen during poll.
            if (!mIsEnabled || mMode != OperationMode::NORMAL ||
                generation != mPollGeneration) continue;
            if ((mPolls[1].revents & (POLLPRI | POLLERR)) && readFpState(mPollFd, mScreenX, mScreenY)) {
                mIsEnabled = false;
                mCallback->postEvents(readEvents(), isWakeUpSensor());
            }
        }
    }
}

std::vector<Event> UdfpsSensor::readEvents() {
    std::vector<Event> events;
    Event event;
    event.sensorHandle = mSensorInfo.sensorHandle;
    event.sensorType = mSensorInfo.type;
    event.timestamp = ::android::elapsedRealtimeNano();
    event.u.data[0] = mScreenX;
    event.u.data[1] = mScreenY;
    events.push_back(event);
    return events;
}

void UdfpsSensor::interruptPoll() {
    wakePoll(mWaitPipeFd[1]);
}

SingleTapSensor::SingleTapSensor(int32_t sensorHandle, ISensorsEventCallback* callback)
    : OneShotSensor(sensorHandle, callback) {
    mSensorInfo.name = "Single Tap Sensor";
    mSensorInfo.type =
            static_cast<SensorType>(static_cast<int32_t>(SensorType::DEVICE_PRIVATE_BASE) + 2);
    mSensorInfo.typeAsString = "org.lineageos.sensor.single_touch";
    mSensorInfo.maxRange = static_cast<float>(kSingleTapMaxY);
    mSensorInfo.resolution = 1.0f;
    mSensorInfo.power = 0;
    mSensorInfo.flags |= SensorFlagBits::WAKE_UP;

    mCoordinatePath = "/sys/devices/platform/goodix_ts.0/gesture/touch_data";

    startPollWorker(kSingleTap, mPolls, mWaitPipeFd, mPollFd);
}

SingleTapSensor::~SingleTapSensor() {
    stopAndJoin(mWaitPipeFd[1]);
    closePollFds(mWaitPipeFd, mPollFd);
}

void SingleTapSensor::activate(bool enable) {
    std::lock_guard<std::mutex> lock(mRunMutex);
    if (enable && !mRunThread.joinable()) {
        startPollWorker(kSingleTap, mPolls, mWaitPipeFd, mPollFd);
    }

    if (!mStopThread && mIsEnabled != enable) {
        // Goodix retains the last tap. Read once before arming so kernfs
        // notifications from before this activation cannot trigger a wake.
        if (enable && mMode == OperationMode::NORMAL) (void)readBool(mPollFd);
        mIsEnabled = enable;
        ++mPollGeneration;
        interruptPoll();
        mWaitCV.notify_all();
    }
}

void SingleTapSensor::setOperationMode(OperationMode mode) {
    std::lock_guard<std::mutex> lock(mRunMutex);
    if (mMode != mode) {
        // Leaving injection mode also starts a new physical listening interval.
        if (!mStopThread && mIsEnabled && mode == OperationMode::NORMAL) {
            (void)readBool(mPollFd);
        }
        mMode = mode;
        ++mPollGeneration;
        interruptPoll();
        mWaitCV.notify_all();
    }
}

void SingleTapSensor::run() {
    std::unique_lock<std::mutex> runLock(mRunMutex);

    while (!mStopThread) {
        if (!mIsEnabled || mMode == OperationMode::DATA_INJECTION) {
            mWaitCV.wait(runLock, [&] {
                return ((mIsEnabled && mMode == OperationMode::NORMAL) || mStopThread);
            });
        } else {
            // Drain stale notifications before taking the generation snapshot.
            drainPoll(mWaitPipeFd[0]);
            const uint64_t generation = mPollGeneration;
            runLock.unlock();
            const int rc = poll(mPolls, 2, -1);
            const int pollError = errno;
            runLock.lock();

            if (mStopThread) break;
            if (rc < 0) {
                if (pollError == EINTR) continue;
                ALOGE("failed to poll: %d", pollError);
                mStopThread = true;
                continue;
            }
            if ((mPolls[0].revents & (POLLERR | POLLHUP | POLLNVAL)) ||
                (mPolls[1].revents & (POLLHUP | POLLNVAL))) {
                ALOGE("sensor poll descriptor failed");
                mStopThread = true;
                continue;
            }
            if (mPolls[0].revents & POLLIN) drainPoll(mWaitPipeFd[0]);
            // A disable/re-enable or mode switch may happen during poll.
            if (!mIsEnabled || mMode != OperationMode::NORMAL ||
                generation != mPollGeneration) continue;
            if ((mPolls[1].revents & (POLLPRI | POLLERR)) && readBool(mPollFd)) {
                mIsEnabled = false;
                mCallback->postEvents(readEvents(), isWakeUpSensor());
            }
        }
    }
}

std::vector<Event> SingleTapSensor::readEvents() {
    std::vector<Event> events;
    Event event;
    event.sensorHandle = mSensorInfo.sensorHandle;
    event.sensorType = mSensorInfo.type;
    event.timestamp = ::android::elapsedRealtimeNano();
    fillEventData(event);
    events.push_back(event);
    return events;
}

void SingleTapSensor::readCoordinates(float* x, float* y) {
    // SystemUI treats negative coordinates as a tap without a position.
    // Leave (0, 0) available for a real tap at the panel origin.
    *x = -1;
    *y = -1;
    std::ifstream file(mCoordinatePath);
    if (!file) {
        ALOGW("Unable to read coordinates at path: %s", mCoordinatePath.c_str());
        return;
    }

    std::string line;
    unsigned int rawX = 0, rawY = 0;

    bool haveX = false, haveY = false, malformed = false;
    while (std::getline(file, line)) {
        if (line.rfind("x:", 0) != 0 && line.rfind("y:", 0) != 0)
            continue;
        const char* start = line.c_str() + 2;
        const unsigned int axisMax = line[0] == 'x' ? kSingleTapMaxX : kSingleTapMaxY;
        char* end = nullptr;
        errno = 0;
        const unsigned long value = std::strtoul(start, &end, 16);
        if (errno != 0 || end == start || end != line.c_str() + line.size() ||
            value > axisMax || *start == '-') {
            malformed = true;
            break;
        }
        if (line[0] == 'x') { rawX = static_cast<unsigned int>(value); haveX = true; }
        else { rawY = static_cast<unsigned int>(value); haveY = true; }
    }
    if (malformed || !haveX || !haveY || file.bad()) {
        ALOGW("Invalid single tap coordinates");
        return;
    }
    *x = static_cast<float>(rawX);
    *y = static_cast<float>(rawY);
}

void SingleTapSensor::fillEventData(Event& event) {
    float x, y;
    readCoordinates(&x, &y);
    event.u.data[0] = x;
    event.u.data[1] = y;
}

void SingleTapSensor::interruptPoll() {
    wakePoll(mWaitPipeFd[1]);
}

}  // namespace implementation
}  // namespace subhal
}  // namespace V2_1
}  // namespace sensors
}  // namespace hardware
}  // namespace android
