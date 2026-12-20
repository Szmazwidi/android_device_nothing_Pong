// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <aidl/android/hardware/power/stats/BnPowerStats.h>

#include "Residency.h"

namespace pong::residency {

namespace hal = ::aidl::android::hardware::power::stats;

class PowerStats final : public hal::BnPowerStats {
  public:
    ndk::ScopedAStatus getPowerEntityInfo(std::vector<hal::PowerEntity>* out) override;
    ndk::ScopedAStatus getStateResidency(const std::vector<int32_t>& ids,
                                         std::vector<hal::StateResidencyResult>* out) override;
    ndk::ScopedAStatus getEnergyConsumerInfo(std::vector<hal::EnergyConsumer>* out) override;
    ndk::ScopedAStatus getEnergyConsumed(const std::vector<int32_t>& ids,
                                        std::vector<hal::EnergyConsumerResult>* out) override;
    ndk::ScopedAStatus getEnergyMeterInfo(std::vector<hal::Channel>* out) override;
    ndk::ScopedAStatus readEnergyMeter(const std::vector<int32_t>& ids,
                                      std::vector<hal::EnergyMeasurement>* out) override;
};

void readCounters(Source source, Sample& sample);

}  // namespace pong::residency
