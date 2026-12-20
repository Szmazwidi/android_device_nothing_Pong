// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>

namespace pong::residency {

// Keep the old Nothing ABI intact. Driver records 0 and 1 on this board
// carry the firmware tags "aosd" and "cxsd". They can overlap in time.
enum class Source { Rpmh, Master };
struct Entity {
    Source source;
    std::string_view key;
    const char* name;
    const char* state;
};

// Entity IDs are stable array indices. A missing SMEM item must never shift
// the IDs already cached by BatteryStatsService.
inline constexpr std::array kEntities = {
        Entity{Source::Rpmh, "vlow", "AOSS", "AOSD"},
        Entity{Source::Rpmh, "vmin", "CX", "CXSD"},
        Entity{Source::Master, "apss", "APSS", "Sleep"},
        Entity{Source::Master, "modem", "Modem", "Sleep"},
        Entity{Source::Master, "adsp", "ADSP", "Sleep"},
        Entity{Source::Master, "adsp_island", "ADSP_Island", "Sleep"},
        Entity{Source::Master, "cdsp", "CDSP", "Sleep"},
        Entity{Source::Master, "slpi", "SLPI", "Sleep"},
        Entity{Source::Master, "slpi_island", "SLPI_Island", "Sleep"},
};

struct Counter {
    uint32_t entries;
    int64_t milliseconds;
};

using Sample = std::array<std::optional<Counter>, kEntities.size()>;

template <typename T>
inline bool hexNumber(std::string_view field, T& out) {
    if (field.empty() || field.front() == '-' || field.size() > 2 * sizeof(T)) return false;
    const auto* end = field.data() + field.size();
    const auto [pos, error] = std::from_chars(field.data(), end, out, 16);
    return error == std::errc{} && pos == end;
}

inline void parse(Source source, std::string_view input, Sample& result) {
    std::array<bool, kEntities.size()> seen{};
    for (size_t i = 0; i < kEntities.size(); ++i) {
        if (kEntities[i].source == source) result[i].reset();
    }
    while (!input.empty()) {
        const auto eol = input.find('\n');
        auto row = input.substr(0, eol);
        const auto first = row.find(':');
        const auto key = row.substr(0, first);
        for (size_t i = 0; i < kEntities.size(); ++i) {
            if (kEntities[i].source != source || kEntities[i].key != key) continue;
            // Do not publish a stale, duplicate or incomplete counter as zero.
            result[i].reset();
            if (seen[i]) break;
            seen[i] = true;
            if (first == row.npos || eol == input.npos) break;
            if (row.back() == '\r') row.remove_suffix(1);
            row.remove_prefix(first + 1);
            const auto delim = row.find(':');
            Counter value{};
            if (delim != row.npos && hexNumber(row.substr(0, delim), value.entries) &&
                hexNumber(row.substr(delim + 1), value.milliseconds)) {
                result[i] = value;
            }
            break;
        }
        if (eol == input.npos) break;
        input.remove_prefix(eol + 1);
    }
}

}  // namespace pong::residency
