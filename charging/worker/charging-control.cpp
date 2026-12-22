#define LOG_TAG "nt-charging-control"

#include <cerrno>
#include <charconv>
#include <chrono>
#include <dirent.h>
#include <fcntl.h>
#include <log/log.h>
#include <optional>
#include <string_view>
#include <unistd.h>
#include "charging-control.h"

namespace {
constexpr char THERMAL_SYSFS[] = "/sys/class/thermal/";
constexpr char USB_CHG_ONLINE[] = "/sys/class/power_supply/usb/online";
constexpr char USB_CHG_TYPE[] = "/sys/class/power_supply/usb/usb_type";
constexpr char BATTERY_SCENARIO_FCC[] = "/sys/class/qcom-battery/scenario_fcc";
constexpr char WLS_CHG_ONLINE[] = "/sys/class/power_supply/wireless/online";
constexpr int CHG_LIMIT_INTERVAL = 500;

// Keep the original thermal curves and table indices.
constexpr int CHG_VOLT_TBL[] = { 9000, 8500, 8000, 7500, 7000, 6500,
                                6000, 5500, 5000, 4500, 4000, 3500,
                                3000, 2500, 2400, 2000, 1600, 1500,
                                1200, 1000, 500, 0 };
constexpr int ppsTempThresholds[] = { 35000, 37000, 39000, 41000, 43000, 48000 };
constexpr int ppsVoltLimit[] = { 4, 6, 10, 12, 15, 21 };
constexpr int qcTempThresholds[] = { 35000, 37000, 39000, 41000, 48000 };
constexpr int qcVoltLimit[] = { 8, 12, 15, 16, 21 };
constexpr int wlsTempThresholds[] = { 35000, 41000, 48000 };
constexpr int wlsVoltLimit[] = { 15, 19, 21 };

enum class Source { Usb, Pps, Wireless };

// A short or corrupt attribute must not turn into a valid numeric prefix.
std::optional<string> readLine(const char* path) {
    const int fd = TEMP_FAILURE_RETRY(open(path, O_RDONLY | O_CLOEXEC));
    if (fd < 0) return std::nullopt;
    char buf[256];
    const ssize_t n = TEMP_FAILURE_RETRY(read(fd, buf, sizeof(buf)));
    close(fd);
    if (n < 2 || n == static_cast<ssize_t>(sizeof(buf)) || buf[n - 1] != '\n') return std::nullopt;
    string text(buf, n - 1);
    if (text.find_first_of("\n\r\0", 0, 3) != string::npos) return std::nullopt;
    return text;
}

std::optional<int> number(const char* path) {
    const auto text = readLine(path);
    if (!text || (*text)[0] < '0' || (*text)[0] > '9') return std::nullopt;
    int value;
    const char* end = text->data() + text->size();
    const auto parsed = std::from_chars(text->data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end) return std::nullopt;
    return value;
}

std::optional<Source> source() {
    const auto usb = readLine(USB_CHG_ONLINE);
    const auto wls = readLine(WLS_CHG_ONLINE);
    if (usb == "0" && wls == "1") return Source::Wireless;
    if (usb != "1" || wls != "0") return std::nullopt;

    const auto types = readLine(USB_CHG_TYPE);
    if (!types) return std::nullopt;
    std::string_view rest(*types);
    std::optional<Source> selected;
    while (!rest.empty()) {
        const auto space = rest.find(' ');
        const auto token = rest.substr(0, space);
        if (token.empty() || space == rest.size() - 1) return std::nullopt;
        if (token.find_first_of("[]") != std::string_view::npos) {
            if (selected) return std::nullopt;
            if (token == "[PD_PPS]") selected = Source::Pps;
            else if (token == "[SDP]" || token == "[DCP]" || token == "[CDP]" ||
                     token == "[ACA]" || token == "[C]" || token == "[PD]" ||
                     token == "[PD_DRP]" || token == "[BrickID]") selected = Source::Usb;
            else return std::nullopt;
        } else if (token.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")
                   != std::string_view::npos) return std::nullopt;
        if (space == std::string_view::npos) break;
        rest.remove_prefix(space + 1);
    }
    return selected;
}

std::optional<int> temperature(Source input) {
    const bool wireless = input == Source::Wireless;
    const char* primary = wireless ? "shell_back" : "shell_front";
    const char* fallback = wireless ? "wls-therm" : "battery";
    DIR* dir = opendir(THERMAL_SYSFS);
    if (!dir) return std::nullopt;

    string preferred, backup;
    bool incomplete = false;
    for (;;) {
        errno = 0;
        const auto* entry = readdir(dir);
        if (!entry) {
            if (errno) incomplete = true;
            break;
        }
        const std::string_view name(entry->d_name);
        constexpr std::string_view prefix = "thermal_zone";
        if (name.substr(0, prefix.size()) != prefix || name.size() == prefix.size() ||
            name.find_first_not_of("0123456789", prefix.size()) != std::string_view::npos) continue;
        const string path = string(THERMAL_SYSFS) + entry->d_name;
        const auto type = readLine((path + "/type").c_str());
        if (!type) {
            incomplete = true;
            continue;
        }
        if (*type != primary && *type != fallback) continue;
        string& slot = *type == primary ? preferred : backup;
        if (!slot.empty()) {
            closedir(dir);
            return std::nullopt;
        }
        slot = path;
    }
    closedir(dir);

    // Use a backup only when the primary is absent, not when a broken read
    // could hide a hot primary. Never use power_supply/battery/temp (deci-C).
    if (preferred.empty() && (incomplete || backup.empty())) return std::nullopt;
    const string& zone = preferred.empty() ? backup : preferred;
    const auto temp = number((zone + "/temp").c_str());
    // A sub-degree reading is indistinguishable from a misplaced deci-C
    // sample (the archived 25 C reading is 250 vs 25000). Don't guess units.
    if (!temp || *temp < 1000) return std::nullopt;
    if (readLine((zone + "/type").c_str()) != (preferred.empty() ? fallback : primary))
        return std::nullopt;
    return temp;
}

template <size_t N>
int lookup(int temp, const int (&thresholds)[N], const int (&limits)[N]) {
    int index = 0;
    for (size_t i = 0; i < N && temp >= thresholds[i]; ++i) index = limits[i];
    return CHG_VOLT_TBL[index];
}

struct Request {
    Source input;
    int previous;
    int target;
};

std::optional<Request> sample() {
    const auto input = source();
    if (!input) return std::nullopt;
    const auto previous = number(BATTERY_SCENARIO_FCC);
    if (!previous || *previous > CHG_VOLT_TBL[0]) return std::nullopt;
    const auto temp = temperature(*input);
    if (!temp) return std::nullopt;
    int target;
    switch (*input) {
        case Source::Usb: target = lookup(*temp, qcTempThresholds, qcVoltLimit); break;
        case Source::Pps: target = lookup(*temp, ppsTempThresholds, ppsVoltLimit); break;
        case Source::Wireless: target = lookup(*temp, wlsTempThresholds, wlsVoltLimit); break;
        default: return std::nullopt;
    }
    return Request{*input, *previous, target};
}
}  // namespace

ChargeStatusListener::~ChargeStatusListener() {
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        stopping = true;
    }
    stateChanged.notify_one();
    if (worker.joinable()) worker.join();
}

bool ChargeStatusListener::current(uint64_t epoch) {
    std::lock_guard<std::mutex> lock(stateMutex);
    return !stopping && mStatus == BatteryStatus::CHARGING && generation == epoch;
}

ChargeStatusListener::Result ChargeStatusListener::updateLimit(uint64_t epoch) {
    const auto request = sample();
    if (!current(epoch)) return Result::Poll;
    if (!request) {
        if (!invalidSample) ALOGE("Skipping invalid charging sample");
        invalidSample = true;
        return Result::Poll;
    }
    invalidSample = false;
    if (request->target == request->previous) {
        retry.reset();
        return Result::Poll;
    }
    // Pace identical numerical increases, never delay a
    // numerical reduction or a changed sample. No new FCC policy or units.
    const bool increasing = request->target > request->previous;
    const int input = static_cast<int>(request->input);
    const bool same = increasing && retry && retry->epoch == epoch &&
                      retry->input == input && retry->previous == request->previous &&
                      retry->target == request->target;
    if (!same) retry.reset();
    if (same && std::chrono::steady_clock::now() < retry->notBefore) return Result::Poll;
    const auto recordAttempt = [&] {
        if (!increasing) return;
        const unsigned attempts = same && retry->attempts < 4 ? retry->attempts + 1 :
                                  (same ? 4 : 1);
        retry = RetryState{epoch, input, request->previous, request->target, attempts,
                           std::chrono::steady_clock::now() +
                               std::chrono::seconds(1u << (attempts - 1))};
    };
    const string value = std::to_string(request->target);
    const size_t length = value.size() + 1;  // Preserve the V2 wire format.
    const int fd = TEMP_FAILURE_RETRY(open(BATTERY_SCENARIO_FCC, O_WRONLY | O_CLOEXEC));
    if (fd < 0) {
        const int error = errno;
        if (error == EOPNOTSUPP) return Result::Unsupported;
        ALOGE("scenario_fcc open failed: %d", error);
        recordAttempt();
        return Result::Poll;
    }
    Result result = Result::Poll;
    // A blocked open is still preparation. Recheck the policy and epoch
    // after it. Do not hold the callback mutex over any sysfs operation.
    const auto fresh = current(epoch) ? sample() : std::nullopt;
    if (fresh && fresh->input == request->input && fresh->previous == request->previous &&
        fresh->target == request->target && source() == request->input && current(epoch)) {
        // Admission is the last locked check above. No userspace check can
        // cancel a write already admitted. Never send a short write's tail
        // or retry EINTR without a fresh generation and new sensor sample.
        const ssize_t written = write(fd, value.c_str(), length);
        const int rc = written < 0 ? -errno : (static_cast<size_t>(written) == length ? 0 : -EIO);
        if (rc == -EOPNOTSUPP) {
            result = Result::Unsupported;
        } else {
            if (rc) ALOGE("scenario_fcc write failed: %d", rc);
            recordAttempt();
        }
        if (!current(epoch)) ALOGD("FCC reserved request finished after state change");
    }
    close(fd);
    return result;
}

void ChargeStatusListener::limitCharge() {
    ALOGD("Start charging limit worker");
    std::unique_lock<std::mutex> lock(stateMutex);
    for (;;) {
        stateChanged.wait(lock, [this] { return stopping || mStatus == BatteryStatus::CHARGING; });
        if (stopping) return;
        const uint64_t epoch = generation;
        lock.unlock();
        const auto result = updateLimit(epoch);
        if (result == Result::Unsupported) {
            // The telemetry-only Pong driver rejects USB SET before GLINK.
            // Retrying cannot program a limit and would keep polling at 2 Hz.
            ALOGW("scenario_fcc unsupported, waiting for a change of charger or status");
            retry.reset();
        }
        lock.lock();
        const auto changed = [this, epoch] { return stopping || generation != epoch; };
        if (result == Result::Unsupported) {
            stateChanged.wait(lock, changed);
        } else {
            stateChanged.wait_for(lock, std::chrono::milliseconds(CHG_LIMIT_INTERVAL), changed);
        }
    }
}

ndk::ScopedAStatus ChargeStatusListener::healthInfoChanged(const HealthInfo& info) {
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        const unsigned mask = (info.chargerAcOnline ? 1u : 0u) |
                              (info.chargerUsbOnline ? 2u : 0u) |
                              (info.chargerWirelessOnline ? 4u : 0u);
        if (stopping || (info.batteryStatus == mStatus && chargerMask == mask)) {
            return ndk::ScopedAStatus::ok();
        }
        mStatus = info.batteryStatus;
        chargerMask = mask;
        ++generation;
        if (mStatus == BatteryStatus::CHARGING && !worker.joinable())
            worker = std::thread([this] { limitCharge(); });
    }
    stateChanged.notify_one();
    return ndk::ScopedAStatus::ok();
}
