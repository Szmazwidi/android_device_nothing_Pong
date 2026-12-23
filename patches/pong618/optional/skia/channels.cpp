// Standalone CPU regression for Skia pixel accessors. Use the same Skia build flags
// and library as libhwui. No Android runtime or display is required.
// SPDX-License-Identifier: Apache-2.0
#include "include/core/SkAlphaType.h"
#include "include/core/SkColor.h"
#include "include/core/SkColorType.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkPixmap.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
struct Layout {
    const char* name;
    SkColorType type;
    unsigned bits, alpha, shift[4];
};
constexpr Layout layouts[] = {
    {"RGBA1010102", kRGBA_1010102_SkColorType, 10, 2, {0, 10, 20, 30}},
    {"BGRA1010102", kBGRA_1010102_SkColorType, 10, 2, {20, 10, 0, 30}},
    {"RGBA10x6", kRGBA_10x6_SkColorType, 10, 10, {6, 22, 38, 54}},
    {"RGBA16", kR16G16B16A16_unorm_SkColorType, 16, 16, {0, 16, 32, 48}},
    {"SRGBA8888", kSRGBA_8888_SkColorType, 8, 8, {0, 8, 16, 24}},
    {"RGBA8888", kRGBA_8888_SkColorType, 8, 8, {0, 8, 16, 24}},
    {"BGRA8888", kBGRA_8888_SkColorType, 8, 8, {16, 8, 0, 24}},
    {"RGB101010x", kRGB_101010x_SkColorType, 10, 0, {0, 10, 20, 0}},
    {"BGR101010x", kBGR_101010x_SkColorType, 10, 0, {20, 10, 0, 0}},
};
static double decode(double v) {
    return v < 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}
static double error(const double ref[4], const SkColor4f& actual) {
    const double v[] = {actual.fR, actual.fG, actual.fB, actual.fA};
    double peak = 0;
    for (int c = 0; c < 4; ++c) {
        if (!std::isfinite(v[c])) std::abort();
        peak = std::max(peak, std::abs(ref[c] - v[c]));
    }
    return peak;
}
static int sweep(const Layout& l, SkAlphaType mode, unsigned step) {
    const unsigned max = (1u << l.bits) - 1;
    const unsigned maxA = (1u << l.alpha) - 1;
    const unsigned a = maxA * step / 3;
    const bool premul = mode == kPremul_SkAlphaType;
    const unsigned limit = premul ? max * step / 3 : max;
    const double alpha = maxA ? double(a) / maxA : 1;
    const SkImageInfo info = SkImageInfo::Make(2, 2, l.type, mode);
    const SkImageInfo linear = SkImageInfo::Make(1, 1, kRGBA_F32_SkColorType, kUnpremul_SkAlphaType);
    // Exercise non-zero coordinates and padded strides, with known guard bytes.
    alignas(8) unsigned char storage[64];
    std::memset(storage, 0x5a, sizeof(storage));
    const SkPixmap pixmap(info, storage, 32);
    const int bytes = info.bytesPerPixel();
    if (bytes != 4 && bytes != 8) std::abort();
    int bad[4] = {};
    double peak[4] = {};
    const int trials = l.bits == 8 ? 256 : 1024;
    for (int t = 0; t < trials; ++t) {
        const unsigned n = unsigned(trials);
        const unsigned i = unsigned(t);
        const unsigned code[] = {i, (i * 197 + 31) % n, n - 1 - i};
        // Every integer value of a full-range 10-bit channel is exercised.
        uint64_t word = uint64_t(a) << l.shift[3];
        if (l.type == kRGBA_10x6_SkColorType && (i & 1u)) word |= 0x003f003f003f003fULL;
        if (!maxA) word |= uint64_t(i % 4) << 30;
        double ref[4] = {0, 0, 0, alpha};
        for (int ch = 0; ch < 3; ++ch) {
            unsigned v = (code[ch] * limit + (n-1)/2) / (n-1);
            word |= uint64_t(v) << l.shift[ch];
            double val = double(v) / max;
            if (l.type == kSRGBA_8888_SkColorType) val = decode(val);
            ref[ch] = (premul && alpha > 0) ? val / alpha : val;
        }
        std::memcpy(storage + 32 + bytes, &word, bytes);
        SkColor c = pixmap.getColor(1, 1);
        SkColor4f f = pixmap.getColor4f(1, 1);
        SkColor4f converted = {};
        if (!pixmap.readPixels(linear, &converted, linear.minRowBytes(), 1, 1)) std::abort();
        const double err[] = {error(ref, SkColor4f::FromColor(c)), error(ref, f),
                              std::abs(alpha - pixmap.getAlphaf(1, 1)), error(ref, converted)};
        // The byte accessors truncate or round. Skia uses an 8-bit unpremultiply
        // table for ordinary RGBA/BGRA 8888, including their float accessor.
        const bool via8 = l.type == kRGBA_8888_SkColorType || l.type == kBGRA_8888_SkColorType;
        const double bounds[] = {1.0/255 + 1e-6, via8 ? 1.0/255 + 1e-6 : 1e-6, 1e-6,
                                 l.type == kSRGBA_8888_SkColorType ? 0.002 : 1e-6};
        for (int ch = 0; ch < 4; ++ch) {
            peak[ch] = std::max(peak[ch], err[ch]);
            bad[ch] += err[ch] > bounds[ch];
        }
        if (t == 0 && step == 1 && premul) {
            std::printf("EXAMPLE %s %016llx %08x %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                        l.name, (unsigned long long)word, c, f.fR, f.fG, f.fB, f.fA,
                        ref[0], ref[1], ref[2], ref[3]);
        }
        uint64_t retained = 0;
        std::memcpy(&retained, storage + 32 + bytes, bytes);
        if (word != retained) std::abort();
    }
    for (int i = 0; i < 64; ++i) {
        if ((i < 32 + bytes || i >= 32 + 2 * bytes) && storage[i] != 0x5a) std::abort();
    }
    std::printf("SWEEP %s %s %u %d %d %d %d %d %.9g %.9g %.9g %.9g\n",
                l.name, premul ? "p" : (mode == kOpaque_SkAlphaType ? "o" : "u"), step, trials,
                bad[0], bad[1], bad[2], bad[3], peak[0], peak[1], peak[2], peak[3]);
    return bad[0] + bad[1] + bad[2] + bad[3];
}
}  // namespace

static int checkPixels() {
    int failures = 0;
    for (auto& l : layouts) {
        failures += sweep(l, kOpaque_SkAlphaType, 3);
        if (!l.alpha) continue;
        for (unsigned a = 0; a <= 3; ++a) {
            failures += sweep(l, kPremul_SkAlphaType, a);
            failures += sweep(l, kUnpremul_SkAlphaType, a);
        }
    }
    std::printf("PIXEL_ERRORS %d\n", failures);
    return failures;
}
#ifndef PONG_COMBINED_TEST
int main() {
    return checkPixels() == 0 ? 0 : 1;
}
#endif
