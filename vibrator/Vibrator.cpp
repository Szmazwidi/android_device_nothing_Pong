/*
 * SPDX-FileCopyrightText: 2025 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "Vibrator.h"

#include <cutils/properties.h>
#include <inttypes.h>
#include <log/log.h>

#include <algorithm>
#include <cerrno>
#include <cmath>

#include "aac_vibra_function.h"

#define RICHTAP_LIGHT_STRENGTH 82
#define RICHTAP_MEDIUM_STRENGTH 91
#define RICHTAP_STRONG_STRENGTH 100

namespace aidl {
namespace android {
namespace hardware {
namespace vibrator {

static CompletionSlot::Callback completionFor(const std::shared_ptr<IVibratorCallback>& callback) {
    if (!callback) return {};
    return [callback] {
        if (!callback->onComplete().isOk()) ALOGW("Vibrator completion delivery failed");
    };
}

Vibrator::Vibrator() {
    uint32_t deviceType = 0;

    int32_t ret = aac_vibra_init(&deviceType);
    if (ret) {
        ALOGE("AAC init failed: %d\n", ret);
        return;
    }

    aac_vibra_looper_start();
    mInitialized = true;

    ALOGI("AAC init success: %u\n", deviceType);
}

ndk::ScopedAStatus Vibrator::getCapabilities(int32_t* _aidl_return) {
    *_aidl_return = IVibrator::CAP_ON_CALLBACK | IVibrator::CAP_PERFORM_CALLBACK |
                    IVibrator::CAP_AMPLITUDE_CONTROL;

    return ndk::ScopedAStatus::ok();
}

int Vibrator::restoreGainLocked() {
    const int ret = aac_vibra_setAmplitude(0xFF);
    if (!ret) mGain = Gain::Default;
    return ret;
}

ndk::ScopedAStatus Vibrator::off() {
    std::unique_lock<std::mutex> lock(mVendorMutex);
    if (!mInitialized)
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_ILLEGAL_STATE));
    if (aac_vibra_looper_stopPerformHe())
        ALOGW("No HE effects to stop!");

    const int ret = aac_vibra_off();
    if (ret) {
        ALOGE("AAC off failed: %d\n", ret);
        return ndk::ScopedAStatus::fromServiceSpecificError(ret ? ret : -EIO);
    }

    if (mGain == Gain::Manual) mGain = Gain::ClearOnStart;
    auto completed = mCompletions.take();
    lock.unlock();
    CompletionSlot::invoke(std::move(completed));
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Vibrator::on(int32_t timeoutMs,
                                const std::shared_ptr<IVibratorCallback>& callback) {
    if (timeoutMs <= 0)
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_ILLEGAL_ARGUMENT));
    std::unique_lock<std::mutex> lock(mVendorMutex);
    if (!mInitialized)
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_ILLEGAL_STATE));
    if (mGain == Gain::ClearOnStart) {
        const int error = restoreGainLocked();
        if (error) return ndk::ScopedAStatus::fromServiceSpecificError(error);
    }
    const int32_t ret = aac_vibra_looper_on(timeoutMs);
    if (ret <= 0) {
        ALOGE("AAC on failed: %d\n", ret);
        return ndk::ScopedAStatus::fromServiceSpecificError(ret ? ret : -EIO);
    }

    // AAC returns the accepted duration in ms (short requests can be
    // rounded up). A discarded request returns zero and owns no callback.
    auto previous = mCompletions.replace(std::chrono::milliseconds(ret),
                                        completionFor(callback));
    lock.unlock();
    CompletionSlot::invoke(std::move(previous));
    return ndk::ScopedAStatus::ok();
}

#ifdef USE_RICHTAP_EFFECT_REMAP
std::optional<uint32_t> mapEffectToPrebakedId(Effect effect) {
    switch (effect) {
        case Effect::CLICK:
        case Effect::DOUBLE_CLICK:
        case Effect::TICK:
            return static_cast<uint32_t>(effect) + 0x1000;

        case Effect::THUD:
        case Effect::POP:
        case Effect::HEAVY_CLICK:
            return static_cast<uint32_t>(effect) + 0x3002;

        default:
            return std::nullopt;
    }
}
#endif

ndk::ScopedAStatus Vibrator::perform(Effect effect, EffectStrength es,
                                     const std::shared_ptr<IVibratorCallback>& callback,
                                     int32_t* _aidl_return) {
    std::unique_lock<std::mutex> lock(mVendorMutex);
    if (!mInitialized)
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_ILLEGAL_STATE));
    int32_t strength;

    if (effect == Effect::TICK || effect == Effect::CLICK)
         effect = Effect::THUD;

    if (effect < Effect::CLICK || effect > Effect::HEAVY_CLICK)
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));

    switch (es) {
        case EffectStrength::LIGHT:
            strength = RICHTAP_LIGHT_STRENGTH;
            break;
        case EffectStrength::MEDIUM:
            strength = RICHTAP_MEDIUM_STRENGTH;
            break;
        case EffectStrength::STRONG:
            strength = RICHTAP_STRONG_STRENGTH;
            break;
        default:
            return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
    }

    if (mGain != Gain::Default) {
        const int error = restoreGainLocked();
        if (error) return ndk::ScopedAStatus::fromServiceSpecificError(error);
    }

#ifdef USE_RICHTAP_EFFECT_REMAP
    auto mappedEffect = mapEffectToPrebakedId(effect);
    if (!mappedEffect.has_value()) {
        ALOGE("Unsupported effect: %d", static_cast<int>(effect));
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
    }

    ALOGD("Performing effect_id=0x%x (mapped from %d), strength=%d",
          mappedEffect.value(), static_cast<int>(effect), strength);

    int32_t ret = aac_vibra_looper_prebaked_effect(mappedEffect.value(), strength);
#else
    int32_t ret = aac_vibra_looper_prebaked_effect(static_cast<uint32_t>(effect), strength);
#endif
    if (ret <= 0) {
        ALOGE("AAC perform failed: %d\n", ret);
        return ndk::ScopedAStatus::fromServiceSpecificError(ret ? ret : -EIO);
    }

    auto previous = mCompletions.replace(std::chrono::milliseconds(ret),
                                        completionFor(callback));
    *_aidl_return = ret;
    lock.unlock();
    CompletionSlot::invoke(std::move(previous));
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Vibrator::getSupportedEffects(std::vector<Effect>* _aidl_return) {
    *_aidl_return = {Effect::CLICK, Effect::DOUBLE_CLICK, Effect::TICK,
                     Effect::THUD,  Effect::POP,          Effect::HEAVY_CLICK};

    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Vibrator::setAmplitude(float amplitude) {
    if (!std::isfinite(amplitude) || amplitude <= 0.0f || amplitude > 1.0f)
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_ILLEGAL_ARGUMENT));
    std::lock_guard<std::mutex> lock(mVendorMutex);
    if (!mInitialized)
        return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_ILLEGAL_STATE));
    const auto tmp = std::max<uint8_t>(1, static_cast<uint8_t>(amplitude * 0xff));

    int32_t ret = aac_vibra_setAmplitude(tmp);
    if (ret) {
        ALOGE("AAC set amplitude failed: %d\n", ret);
        return ndk::ScopedAStatus::fromServiceSpecificError(ret ? ret : -EIO);
    }

    mGain = Gain::Manual;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Vibrator::setExternalControl(bool enabled __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getCompositionDelayMax(int32_t* maxDelayMs __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getCompositionSizeMax(int32_t* maxSize __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getSupportedPrimitives(
    std::vector<CompositePrimitive>* supported __unused) {
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Vibrator::getPrimitiveDuration(CompositePrimitive primitive __unused,
                                                  int32_t* durationMs __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::compose(const std::vector<CompositeEffect>& composite __unused,
                                     const std::shared_ptr<IVibratorCallback>& callback __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getSupportedAlwaysOnEffects(std::vector<Effect>* _aidl_return __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::alwaysOnEnable(int32_t id __unused, Effect effect __unused,
                                            EffectStrength strength __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::alwaysOnDisable(int32_t id __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getResonantFrequency(float* resonantFreqHz __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getQFactor(float* qFactor __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getFrequencyResolution(float* freqResolutionHz __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getFrequencyMinimum(float* freqMinimumHz __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getBandwidthAmplitudeMap(std::vector<float>* _aidl_return __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getPwlePrimitiveDurationMax(int32_t* durationMs __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getPwleCompositionSizeMax(int32_t* maxSize __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::getSupportedBraking(std::vector<Braking>* supported __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

ndk::ScopedAStatus Vibrator::composePwle(const std::vector<PrimitivePwle>& composite __unused,
                                         const std::shared_ptr<IVibratorCallback>& callback __unused) {
    return ndk::ScopedAStatus(AStatus_fromExceptionCode(EX_UNSUPPORTED_OPERATION));
}

}  // namespace vibrator
}  // namespace hardware
}  // namespace android
}  // namespace aidl
