/*
 * Copyright (C) 2024 LibreMobileOS Foundation
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "CameraProviderExtension.h"
#include <cerrno>
#include <fstream>
#include <log/log.h>

namespace {
constexpr char kSwitch[] = "/sys/class/leds/led:switch_2/brightness";
constexpr const char* kChannels[] = {
    "/sys/class/leds/led:torch_0/brightness",
    "/sys/class/leds/led:torch_3/brightness",
};
constexpr int kDefault = 50;
constexpr int kMaximum = 230;
// Pong's active torch channels specify qcom,ires-ua = 12500. The driver
// rounds this to 13 mA when it clamps a nonzero request to its minimum.
constexpr int kMinimumCurrent = 13;
// CameraProviderManager serializes the extension calls with mInterfaceMutex.
int lastLevel = 0;

int readLevel(const char* path) {
    std::ifstream file(path);
    int level;
    return (file >> level) ? level : -EIO;
}

bool writeLevel(const char* path, int value) {
    std::ofstream file(path);
    file << value;
    file.close();
    if (file.fail()) ALOGE("Torch write failed: %s", path);
    return !file.fail();
}

bool matchesLevel(int requested, int measured) {
    return measured == requested || (requested < kMinimumCurrent && measured == kMinimumCurrent);
}
}

bool supportsTorchStrengthControlExt() { return true; }
bool supportsSetTorchModeExt() { return false; }
int32_t getTorchMaxStrengthLevelExt() { return kMaximum; }
int32_t getTorchDefaultStrengthLevelExt() { return kDefault; }

int32_t getTorchStrengthLevelExt() {
    int gate = readLevel(kSwitch);
    if (gate < 0) return -EIO;
    if (gate == 0) return kDefault;
    // The PMIC rounds low currents. Camera2 reports the requested logical level.
    int level = readLevel(kChannels[0]);
    if (level != readLevel(kChannels[1])) return -EIO;
    if (lastLevel > 0 && matchesLevel(lastLevel, level)) return lastLevel;
    return level > 0 && level <= kMaximum ? level : -EIO;
}

int32_t setTorchStrengthLevelCheckedExt(int32_t level, bool enabled) {
    // The camera provider owns switch_2. A zero sysfs write detaches LED triggers.
    if (!enabled) {
        lastLevel = 0;
        return 0;
    }
    if (level <= 0 || level > kMaximum) return -EINVAL;
    lastLevel = 0;
    for (const char* path : kChannels) {
        if (!writeLevel(path, level)) return -EIO;
    }
    // Both channels are in the same PMIC symmetry group. Read them after
    // programming the pair, once the driver has recalculated their currents.
    int actual = readLevel(kChannels[0]);
    if (actual != readLevel(kChannels[1]) || !matchesLevel(level, actual)) return -EIO;
    lastLevel = level;
    return 0;
}

void setTorchStrengthLevelExt(int32_t level, bool enabled) {
    (void)setTorchStrengthLevelCheckedExt(level, enabled);
}
void setTorchModeExt(bool enabled) {
    setTorchStrengthLevelExt(kDefault, enabled);
}
