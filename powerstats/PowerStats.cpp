// SPDX-License-Identifier: Apache-2.0
#include "PowerStats.h"

namespace pong::residency {
using Status = ndk::ScopedAStatus;

Status PowerStats::getPowerEntityInfo(std::vector<hal::PowerEntity>* out) {
    out->clear();
    out->reserve(kEntities.size());
    for (size_t i = 0; i < kEntities.size(); ++i) {
        const auto& entity = kEntities[i];
        out->push_back({.id = static_cast<int32_t>(i),
                        .name = entity.name,
                        .states = {{.id = 0, .name = entity.state}}});
    }
    return Status::ok();
}

Status PowerStats::getStateResidency(const std::vector<int32_t>& ids,
                                     std::vector<hal::StateResidencyResult>* out) {
    out->clear();
    std::array<bool, kEntities.size()> selected{};
    selected.fill(ids.empty());
    bool rpmh = ids.empty();
    bool master = ids.empty();
    for (int32_t id : ids) {
        if (id < 0 || static_cast<size_t>(id) >= kEntities.size()) {
            return Status::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        }
        selected[id] = true;
        if (kEntities[id].source == Source::Rpmh) rpmh = true;
        else master = true;
    }

    // One read per required node. Missing providers can appear after module
    // load. The AIDL contract permits omitting currently unavailable results.
    Sample sample{};
    if (rpmh) readCounters(Source::Rpmh, sample);
    if (master) readCounters(Source::Master, sample);
    for (size_t i = 0; i < selected.size(); ++i) {
        if (!selected[i] || !sample[i]) continue;
        // The sysfs interface exposes no time of last entry. Leave that
        // unsupported field at its default, never substitute the sample time.
        hal::StateResidency state{};
        state.id = 0;
        state.totalTimeInStateMs = sample[i]->milliseconds;
        state.totalStateEntryCount = sample[i]->entries;
        out->push_back({.id = static_cast<int32_t>(i), .stateResidencyData = {state}});
    }
    return Status::ok();
}

// Pong provides state counters here, not calibrated per-rail energy readings.
Status PowerStats::getEnergyConsumerInfo(std::vector<hal::EnergyConsumer>* out) {
    out->clear();
    return Status::ok();
}

Status PowerStats::getEnergyConsumed(const std::vector<int32_t>& ids,
                                      std::vector<hal::EnergyConsumerResult>* out) {
    out->clear();
    return ids.empty() ? Status::ok() : Status::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
}

Status PowerStats::getEnergyMeterInfo(std::vector<hal::Channel>* out) {
    out->clear();
    return Status::ok();
}

Status PowerStats::readEnergyMeter(const std::vector<int32_t>& ids,
                                    std::vector<hal::EnergyMeasurement>* out) {
    out->clear();
    return ids.empty() ? Status::ok() : Status::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
}
}  // namespace pong::residency
