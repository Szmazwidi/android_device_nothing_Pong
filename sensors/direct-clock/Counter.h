// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Pong Project

#pragma once

#include "DirectClock.h"

#include <errno.h>

namespace pong::sensors {

inline int measureOffset(int64_t* delta) {
    uint64_t hz;
    asm volatile("mrs %0, cntfrq_el0" : "=r"(hz));
    int64_t best = INT64_MAX;
    for (unsigned attempt = 0; attempt < 8; ++attempt) {
        timespec start, end;
        uint64_t ticks;
        if (clock_gettime(CLOCK_BOOTTIME, &start)) return -errno;
        asm volatile("isb\n\tmrs %0, cntvct_el0\n\tisb" : "=r"(ticks) :: "memory");
        if (clock_gettime(CLOCK_BOOTTIME, &end)) return -errno;
        int64_t a, b, sample;
        if (toNs(start, &a) && toNs(end, &b) && offsetNs(a, ticks, b, hz, &sample) && b - a < best) {
            *delta = sample;
            best = b - a;
            if (best <= 250) break;
        }
    }
    return best == INT64_MAX ? -EAGAIN : 0;
}

}  // namespace pong::sensors
