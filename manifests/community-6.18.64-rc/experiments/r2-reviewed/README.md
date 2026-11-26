# Pong Community RC2 R2

This source overlay describes the R2 OTA that booted on the Nothing Phone (2)
with Android 17 build `1795009331`. This branch applies the Android charging
daemon and device-side LHDC configuration changes to the published RC2 device
tree.

## Rebuild inputs

Start with the [pinned RC2 source checkout](../../README.md#full-android-source-checkout)
and its [manifest](../../full.xml). Check out this branch at
`device/nothing/Pong` in that source tree. Use the following revisions and
patches for the remaining components.

| Component | Revision or input |
| --- | --- |
| [Kernel](https://github.com/Szmazwidi/android_kernel_nothing_sm8475-6.18/commit/9a9979c4b40872c3c06ac9ea7efde9efac4408e5) | `9a9979c4b40872c3c06ac9ea7efde9efac4408e5` |
| [Kernel modules](https://github.com/Szmazwidi/android_kernel_nothing_sm8475-modules-6.18/commit/8abea91ab40dfdd454626b09681589e574b043b8) | `8abea91ab40dfdd454626b09681589e574b043b8` |
| DerpFest Bluetooth | `2b3aafd7807d7e99606136e542936c325a7507bf` plus [external LHDC source patch](external-lhdcv5.patch) |
| LineageOS SM8450 audio policy | `25c64ed45218ef124659047b441167051cb0cf5c` plus the same external patch |
| ParanoidGlyphPhone2 | `81443b0faebc7290c240a6f1b00ddc0c3fc39965` plus [the two original Glyph app commits](glyph-phone2.mbox) |

Apply `external-lhdcv5.patch` from the Android checkout root with `git apply`.
Apply `glyph-phone2.mbox` with `git am` in
`packages/apps/ParanoidGlyphPhone2`. The Pong device tree already carries the
two device hunks of the [original LHDC patch](../lhdcv5/LHDCv5-selective-RC2.patch).
The [original LHDC notes](../lhdcv5/README.md) record the Nothing OS routing
reference and AOSP reuse.

The installed image kept the RC2 recovery, so the charging daemon change
applies to the Android vendor image only. The module changes cover Goodix,
USB-C UCSI, reserved DMA heaps, VIDC IRQ teardown, panel TE and Glyph.
The kernel probe was enabled with `pong.snapuserd_kill_trace=1` and
`pong.snapuserd_timeline=1`. The signed build set
`ro.virtual_ab.io_uring.enabled=false` in the vendor image and generated the
full OTA with `ota_from_target_files --disable_ublk`. Use the existing
[RC2 signing guidance](../../README.md) with your own keys.

## Verification and checks

One full B-to-A OTA finished merging in Android. Credential-encrypted data
was available. Readback matched the changed files and the active Bluetooth
JNI library. The charging service ran and availability still read
`false`. LHDC v5 uses the experimental software path. Playback was outside
this trial.

For daily use, check Glyph notifications and PowerShare, the display and
touch after wake, USB charging and data, and recording and playback of a
1080p clip. Ordinary Bluetooth audio and reconnection are useful regression
checks with any supported receiver.
