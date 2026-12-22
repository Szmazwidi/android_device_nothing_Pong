// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Pong Project

#pragma once

#include <stdint.h>
#include <time.h>

namespace pong::sensors {

// Only for the structured Android channels of Pong's sensors.ssc.so.
// QTI sns_direct_channel.proto (qualcomm/sensinghub, 32d449753327):
// config_msg is a oneof. The OEM serializer emits the selected key first.
// Neither a remove request (101) nor a clock update (102) starts a stream.
inline bool startsStream(const uint8_t* message, int length) {
    return message && length >= 3 && message[0] == 0xa2 && message[1] == 0x06;  // 100, wire 2
}

inline bool toNs(const timespec& t, int64_t* ns) {
    constexpr int64_t billion = 1000000000;
    if (t.tv_sec < 0 || t.tv_nsec < 0 || t.tv_nsec >= billion ||
        t.tv_sec > (INT64_MAX - t.tv_nsec) / billion) {
        return false;
    }
    *ns = t.tv_sec * billion + t.tv_nsec;
    return true;
}

// The APSS structured stream uses elapsedRealtimeNano() - QTimer in ns.
// Accept only a bounded CLOCK_BOOTTIME bracket around the counter read.
// The absolute delta varies between boots, including after a warm reboot.
inline bool offsetNs(int64_t before, uint64_t ticks, int64_t after, uint64_t hz, int64_t* delta) {
    if (!hz || !ticks || before < 0 || after < before || after - before > 20000) return false;
    const auto ns = static_cast<unsigned __int128>(ticks) * 1000000000 / hz;
    if (ns > INT64_MAX) return false;
    *delta = before + (after - before) / 2 - static_cast<int64_t>(ns);
    return true;
}

template <typename Read, typename Send>
int configure(Read readOffset, Send send, uint64_t remote, int channel,
              const uint8_t* message, int length) {
    if (startsStream(message, length)) {
        int64_t delta = 0;
        const int error = readOffset(&delta);
        if (error) return error;
        // set_ts_offset (102, wire 2), 9 bytes, ts_offset (1, fixed64).
        uint8_t offset[12] = {0xb2, 0x06, 0x09, 0x09};
        for (unsigned i = 0; i < 8; ++i) {
            offset[4 + i] = static_cast<uint8_t>(static_cast<uint64_t>(delta) >> (8 * i));
        }
        // Synchronous config, no outstanding requests or cached channel IDs.
        // Leave the OEM refresh after each start and its periodic updates intact.
        const int rc = send(remote, channel, offset, sizeof(offset));
        if (rc) return rc;
    }
    return send(remote, channel, message, length);
}

}  // namespace pong::sensors
