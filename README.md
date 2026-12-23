# Pong · Android 17 / LineageOS 24.0 · Linux 6.18.66

[Szmazwidi](https://github.com/Szmazwidi) and OpenAI Codex co-develop this port. See the [commit-by-commit credits](docs/PONG-AUTHORS.md).

This tree starts from the LineageOS 302 lab configuration and includes
selected changes tested on later builds.
It requires separately supplied firmware, vendor libraries and a matching
signed kernel and module set. A clean rebuild of the three public trees
has not been verified. Earlier DerpFest manifests are historical.

| Component | Source |
| --- | --- |
| Common kernel | [6.18.66](https://github.com/Szmazwidi/android_kernel_nothing_sm8475-6.18/tree/c3520594aa3bd0c0ea1bb37a20e61e204aaf222c) |
| Android display, SDSP, radio, Goodix and device trees | [modules](https://github.com/Szmazwidi/android_kernel_nothing_sm8475-modules-6.18/tree/02a9c3d081a162a2ba6d00bdd3bd68db448ee5ed) |
| Recovery and charging display module | [PANEL178](https://github.com/Szmazwidi/android_kernel_nothing_sm8475-modules-6.18/tree/d59707796d6d73906b74aeeef8ea75fc7a949e0e) |
| Android changes and toolchain pin | [patch list and base revisions](patches/pong618/README.md) |
| Older variants and alternatives | [archive](patches/pong618/archive) |

## Check the selected source files

Use the modules revision above for the 310 Android display driver and
the newer Goodix SPI aliases. The display source matches build 311.
The Goodix alias change matches the later module in 326. Keep the
PANEL178 checkout separate for recovery and charging. The previous
[module reference](https://github.com/Szmazwidi/android_kernel_nothing_sm8475-modules-6.18/tree/f34253d8b26efaa8f4faaa2a9483767e78d106b3)
predates the DSI and SPI changes. The device tree recipe is unchanged.

Run the [read-only checker](tools/check-source-set.py) in this device
checkout. Provide the paths to the source trees. Each group can be
checked separately.

```sh
python3 tools/check-source-set.py --modules "$MODULES" --recovery "$PANEL178"
python3 tools/check-source-set.py --android "$ANDROID_BUILD_TOP"
```

The first command compares 353 Android module inputs and 338 recovery
inputs. For the optional first-frame trial in 314 and 326, follow the
[modules instructions](https://github.com/Szmazwidi/android_kernel_nothing_sm8475-modules-6.18/blob/02a9c3d081a162a2ba6d00bdd3bd68db448ee5ed/README.md)
and add `--first-tx` after applying the change. The trial has host
coverage only. The owner observed a brief display flash on 311.

The second command checks the five optional patch files and the six
HDR source and test files in the [reference set](docs/source-set-61866.json).
By default it expects the original HDR files. After applying any of the
[optional patches](patches/pong618/README.md), pass their names, for
example `--hdr hwui skia ultrahdr` for all three. Apply the full Skia
series in order. Other build changes, such as the independent Skia
Android.bp adjustment, are outside this check.

The combined ARM64 build reproduced both shared libraries and the
Ultra HDR test executable from the separate builds byte for byte.
These comparisons cover selected inputs and outputs. A full ROM
rebuild and hardware testing of the combined changes are pending.

## Display inputs

The default 6.18 path is `device/nothing/Pong-kernel-display287`.
Set `PONG_618_PREBUILT_DIR` at build time to use a separate, complete
input directory. Use a separate output directory for each build profile.
R7 inputs provide both `modules.options.vendor_boot` and
`modules.options.vendor_dlkm`. Only the original display280, goodix195,
panel178 and media125 paths use a shared driver. All new R7 directories
must include the recovery driver and list `msm_drm.ko` exactly once
in `modules.list.vendor_boot`.

Start with the complete matching Goodix195 layout, including its load
lists and options. Replace these inputs while retaining the other files.

| Relative path | Input |
| --- | --- |
| `dtb/pong.dtb` and `dtbo.img` | [Reproducible device trees](https://github.com/Szmazwidi/android_kernel_nothing_sm8475-modules-6.18/blob/02a9c3d081a162a2ba6d00bdd3bd68db448ee5ed/tools/images/pong618/dt/README.md) |
| `modules/msm_drm.ko` | Android display from the current modules revision |
| `modules/frpc-legacy-sdsp.ko` | Sensor DSP driver from the current modules revision |
| `recovery/msm_drm.ko` | Original PANEL178 display from the earlier modules revision |

Use the same ABI and module signing identity throughout the build.
[The ramdisk rule](display-ramdisk/Android.mk) keeps the versioned Android
module separate from the shared recovery and charger path. Preserve the
two mode-specific empty lists. Missing lists can select the Android driver
during recovery. The input directory is local to the build. No private key,
signed device image, or vendor library is provided here.

## Direct reads from verified filesystems

Apply the [Toybox patch](patches/pong618/current/external_toybox.patch)
in the listed Android project. It page-aligns the direct I/O buffer and
the ring wrap point for unequal input and output sizes. A 4 KiB direct
read from framework.jar previously returned EIO when a block spanned
two pages. The patched applet ran separately on build 311 and returned
five matching byte ranges, including the failing one. The installed
system binary remained unchanged. No dm-verity settings were changed.

The linked modules tree also restores the UFS monitor source used by
the signed driver. Its 30 ms default and mq-deadline policy are unchanged.

## Sensor service on Android 17

The 6.18 product defaults to `android.hardware.sensors-service.nothing-aidl`
(stable AIDL V3), matching build 311. The 5.10 and 5.15 profiles default
to Nothing HIDL 2.1. Set `PONG_SENSORS_AIDL := false` for HIDL or
`PONG_SENSORS_AIDL := true` for AIDL before inheriting
`device/nothing/Pong/device.mk` to override the default.

Install exactly one provider. Both use the same SSC and Nothing sub-HALs.
Keep the [AOSP source inventory](sensors/aidl/provenance.json) and the
matching [platform patches](patches/pong618/README.md).

The optional [direct-channel clock adapter](sensors/direct-clock/README.md)
keeps the existing vendor selection by default. It requires a separate
extraction step and device tests.

## Charging service selection

The default Android service and the recovery service use the original
charging implementation. On 6.18, `PONG_CHARGING_WORKER=true` selects a
single polling worker for the Android vendor service. Recovery and the
5.10 and 5.15 profiles retain the original implementation. The worker
keeps the existing temperature curves. Physical charging limits still
need testing on the phone.

## Verified behavior and limits

- Build 302 booted after an incremental update from 296. All thirteen
  image hashes and 293 module files matched after merge. The same display
  module needed one panel status retry and logged seven RSC vblank
  timeouts after switches to 60 Hz. Visual handoff remains unverified.
- On 296 the test app could not open any of the advertised direct sensor
  channels. After the SDSP change all 14 sensor and rate combinations
  delivered records and stopped. Thirteen passed the full timing checks.
  The uncalibrated gyroscope at `RATE_VERY_FAST` produced a backwards
  timestamp on its fourth sample in three of eight follow-up runs.
  With the same five clients the HAL retained 40 file descriptors and
  18 threads. No direct connections remained open.
- Build 296 booted after an incremental update from 290. All thirteen
  image hashes matched after merge on the lab phone. The old slot is
  not a confirmed independent backup. These are development builds.
- On 290 Android detected nine low-power states through AIDL PowerStats V2.
  All 31 returned count/time pairs agreed with driver reads bracketing
  the calls. Energy meters and last-entry timestamps are unavailable.
- The same fixed-source SurfaceView test selected 120 Hz for 23.976,
  24, 48 and 50 fps on 290. At 24 fps the mean absolute interval error
  fell from 8.36 to 1.22 ms. The test does not measure optical LTPO
  rates, battery life or decoded playback.
- Both services exposed the same 41 hardware sensors and 49 Android
  descriptors. On 296 the accelerometer, gyroscope and rotation vector
  delivered 1,492 events across immediate and batched runs at 50 Hz.
  All six flushes completed. The service returned to 28 descriptors
  and 14 threads. The test did not simulate resource exhaustion on the
  phone. The ARM64 sub-HAL was tested separately in QEMU for that case.
  Physical wake gestures after deep sleep still need testing on AIDL.
- Two ADPF sessions sharing a thread previously displaced each other's
  retry state. In matched windows the process recorded 38.03 denied
  requests per second on 296, down from 166.83 on 290. The requested
  minimum still failed to take effect. Battery life was not measured.
- RichTap cancellation uses one worker. CameraX initialization is covered
  by the Aperture patch.
- AC-3 and E-AC-3 stereo playback passed 24 cases on build 258. The
  dependency, channel and end-of-stream changes are included here.
  Multichannel audio, Atmos and AC-4 remain outside that result.
- The intermittent boot glitch remains open. On 296 the first panel
  status read succeeded. No observer was present for the transition.

## Source lineage

The sensor changes build on Fabian Leutenegger (05d7a8842d76), Tyler
Trephan (caccdca146ba) and Cosmin Tanislav (b45de8d285f6 and e21b07882465).
Keep the [AOSP provenance file](sensors/aidl/provenance.json). DeviceExtras
retains Pong Development and Ghosuto's work (c790ca934844). The earlier
threshold from Adithya R (ea6ddfa00e66) remains active for the legacy
configuration.

The [gotenksIN policy](https://github.com/redducc-stuff/android_device_nothing_phone2/commit/d1af8cc1a0218c096a75c2b6bed12e4febc7bcab)
and [redducc's follow-up](https://github.com/redducc-stuff/android_device_nothing_phone2/commit/5c8998047da207c3c2f7efdc92939c4be4e0efde)
were comparison points. Pong reads two different RPMh files on 6.18.
The service in this tree is a local implementation.

## Historical integrations and credits


## Pong 6.18.66 torch integration

[Szmazwidi](https://github.com/Szmazwidi) maintains and co-develops the Pong
port with OpenAI Codex. For [the two-channel torch change](https://github.com/Szmazwidi/android_device_nothing_Pong/commit/a9fe6434e25dd3ce8c943edba11a8a64c8b27068),
Szmazwidi contributed the project baseline and hardware validation, including
visual confirmation that the torch went out. This mattered because the two
channel settings remained latched even when the light was off.

The tested pair includes [the camera service patch](patches/frameworks-av/0001-pong-checked-torch.patch)
for DerpFest-AOSP frameworks/av at `e90c7fbb4ad6b424a48e90f1517c9ae786837ce7`.
The camera extension builds on work by the LibreMobileOS Foundation, Dhina17,
bengris32 and John Galt. Existing licenses and author credits apply.

## Historical CLG43 build notes

This branch packages the CLG43 community source candidate for Android 17 and
Linux 6.18.60, with 293 signed modules and 100 first-stage modules. Select the
matching community prebuilt and kernel/module manifest as one coherent set.
The public source recipe and distribution limits are recorded in the companion
module repository's Community CLG43 guide and in [release qualification](RELEASE-CLG43.md).
The matching complete ROM snapshot and build commands are in
[the community build recipe](manifests/community-clg43/README.md).

The community kernel uses forced native module signature verification and
omits the handset-specific LAB write, mount and exact-payload restrictions.
Device and ROM qualification, firmware compatibility, encryption and supported
RAM/UFS variants remain recorded separately from host build results.

The older September instructions below describe the historical 5.10 snapshot.

Device configuration for the **Nothing Phone (2)** (`Pong`) targeting **Android 17 / LineageOS 24.0**.

> **Status:** community / development bring-up<br>
> **Branch:** `pong-6.18` (historical base: `lineage-24.0`)<br>
> **Android:** 17<br>
> **Device:** Nothing Phone (2)<br>
> **Codename:** `Pong`

This is not an official LineageOS-supported device tree.

## Repositories

The following nine Pong-specific projects were verified against the local checkout,
`.repo/local_manifests/pong.xml`, the resolved manifest and public branch tips on
2026-09-14. The three maintained forks use `lineage-24.0`.

| Checkout path | Repository | Tracking branch |
| --- | --- | --- |
| `device/nothing/Pong` | [Szmazwidi/android_device_nothing_Pong](https://github.com/Szmazwidi/android_device_nothing_Pong) | `lineage-24.0` |
| `vendor/nothing/Pong` | [Szmazwidi/android_vendor_nothing_Pong](https://github.com/Szmazwidi/android_vendor_nothing_Pong) | `lineage-24.0` |
| `kernel/nothing/sm8475` | [Szmazwidi/android_kernel_nothing_sm8475](https://github.com/Szmazwidi/android_kernel_nothing_sm8475) | `lineage-24.0` |
| `kernel/nothing/sm8475-modules` | [Pong-Development/kernel_nothing_sm8475-modules](https://github.com/Pong-Development/kernel_nothing_sm8475-modules) | `test` |
| `kernel/nothing/sm8475-devicetrees` | [Nothing-phone-2-Development/android_kernel_nothing_sm8475-devicetrees](https://github.com/Nothing-phone-2-Development/android_kernel_nothing_sm8475-devicetrees) | `lineage-23.0` |
| `hardware/dolby` | [Pong-Development/hardware_dolby](https://github.com/Pong-Development/hardware_dolby) | `16` |
| `hardware/qcom-caf/sm8450/display` | [Pong-Development/hardware_qcom-caf_sm8450_display](https://github.com/Pong-Development/hardware_qcom-caf_sm8450_display) | `16.2` |
| `packages/apps/GlyphAdapter` | [Pong-Development/packages_apps_GlyphAdapter](https://github.com/Pong-Development/packages_apps_GlyphAdapter) | `16` |
| `packages/apps/ParanoidGlyphPhone2` | [Pong-Development/packages_apps_ParanoidGlyph](https://github.com/Pong-Development/packages_apps_ParanoidGlyph) | `17` |

The base manifest is `LineageOS/android`, branch `lineage-24.0`; the audited
manifest commit is `ad6b6d6bfc16cb0cd3c39db18685a72a6a43985a`.
It supplies the remaining platform dependencies, including Qualcomm common/audio,
Google interfaces and power libraries, Lineage interfaces, vendor Qualcomm sources,
SEPolicy and the `clang-r563880c` toolchain. Do not replace them with guessed device forks.

The display project replaces `hardware/qcom-caf/sm8450/display` from the base
manifest. Install only one Pong local manifest at a time.

| Manifest | Purpose |
| --- | --- |
| [pong-a17.xml](manifests/pong-a17.xml) | Tracks the verified branches; platform and dependencies may advance. |
| [pong-a17-known-good.xml](manifests/pong-a17-known-good.xml) | Pins nine Pong project commits only; the base platform still floats. |
| [pong-a17-full-known-good.xml](manifests/pong-a17-full-known-good.xml) | Full resolved snapshot of 1,245 projects, used with the captured local patches below. |

**The nine-project overlay alone does not reproduce the working tree.** The audit
found uncommitted changes in 13 projects (101 files), including required platform
build fixes and a missing comma in Dolby. These are included in
[the snapshot patch bundle](manifests/patches/series.json), with original revisions
and before/after SHA-256 checksums. See [snapshot notes](manifests/README.md).

## Android 17 changes

### Fingerprint

On **`pong-6.18`**, `device.mk` selects the **AIDL** service
`android.hardware.biometrics.fingerprint-service.nothing` and
`libudfps_extension.nothing`. The implementation is in `fingerprint/`; it links
the fingerprint V4 NDK library and its source VINTF fragment declares version 1.
The separate Goodix vendor extension remains HIDL 2.1.

The repository also retains the HIDL 2.3 implementation in `hidl/fingerprint/`.
Earlier testing reported successful enrollment/authentication with HIDL after
an older AIDL integration failed Goodix secure preprocessing. That result is
historical; it does not mean this branch currently selects HIDL or establish
current AIDL enrollment success. Do not install both standard services together.

The AIDL wrapper now refuses a session when the legacy hardware module is
unavailable, rather than constructing a Session with a null device and crashing.
A later session request retries opening the hardware, so late driver availability
can recover without abandoning AIDL. This change does not erase fingerprint
records, modify the Goodix TA, or change persist calibration. Host build validation
and actual enrollment/authentication tests are separate requirements.

On 6.18, init now loads `goodix_fp` and applies its node ownership before
`class late_start` publishes the AIDL service. The service checks that the
legacy device opens before registering its Binder endpoint; otherwise init
can restart it without publishing a permanently unusable endpoint. The later
boot-complete action is an idempotent start, not a second HAL restart. One
normal cold boot had zero HAL deaths and the user confirmed saved-finger
unlock after the required initial PIN unlock. Enrollment, AOD and prolonged
suspend remain separate qualification items.

When the legacy device remains unavailable, `createSession` returns Binder
`STATUS_DEAD_OBJECT`. The Android fingerprint client catches the resulting
`RemoteException`; an AIDL `EX_ILLEGAL_STATE` instead escapes that catch and can
crash `system_server`. This corrects the unavailable-hardware path introduced
by `09174d8b7b3fe400a59bfb34c5a2501e98e04686`. The upstream duplicate-session
`CHECK` is retained to contain that contract violation to the HAL process.
This is a startup and failure-containment fix; successful initialization does
not establish reliable enrollment or unlocking on every boot.

### Native CDSP and camera startup

`TARGET_PONG_KERNEL=6.18` builds the native CDSP default listener from the
unsquashed Qualcomm FastRPC v1.0.8 subtree. Separate library/executable names
preserve the proprietary ADSP/SDSP clients and the original CDSP binary for
other profiles. See [source and local adaptation scope](fastrpc/README.md).
The source-built listener ran in `vendor_cdsprpcd` under Enforcing using the
matching native endpoint and Qualcomm DMA heap, without the old ENODEV loop.
This is listener qualification, not coverage of arbitrary DSP applications.

The 6.18 camera observer only asks CameraService for the count of physical,
backward-compatible cameras. It neither opens cameras nor records frames.
A direct platform query avoids NDK listener callbacks and virtual-device
service lookup permissions. Init limits an empty-list recovery request to
one provider refresh per boot. No additional SELinux allow rule is required.
This is recovery of startup enumeration; it does not replace camera-driver
power-management fixes or qualify every camera mode.

### Sensor service selection

The [product selection](#sensor-service-on-android-17) installs one
`ISensors/default` provider. Both services load `sensors.ssc.so` and
`sensors.nothing.so` as listed in `configs/hals.conf`.

The AOSP AIDL V3 frontend uses the existing Nothing HalProxy and event
callback for pickup-gesture normalization and scalar-event filtering.
It retains the proprietary SSC sub-HAL. The imported AOSP files,
revision, local adaptation and file hashes are recorded in
`sensors/aidl/provenance.json`. Original author and license notices remain.

The AIDL service passed the binary, offline VINTF/FCM and executable
context checks with the existing SELinux policy. See the [lab results](#verified-behavior-and-limits)
for the sensor list, batching, flush and direct channels. Check direct
channel timing, gestures, wake-up acknowledgments and repeated suspend
and resume on each candidate image.

### Wireless Display

Android 17 compatibility patches are included for the proprietary WFD stack.

They currently include:

- adding `libinput_shim.so` to `libwfdnative.so`;
- removing the obsolete `android.hidl.base@1.0.so` dependency;
- removing the obsolete `libheif.so` dependency from `libwfdcommonutils.so`;
- allowing `lseek` in the `tcmd` seccomp policy.

The corresponding blob changes are reproduced through device-side blob fixups rather than relying only on manually patched proprietary binaries.

These are compatibility fixes for the WFD stack; they should not be interpreted as a claim that every Android 17 desktop-mode or external-display path is fully supported.

### QCA6490 Wi-Fi / Bluetooth power sequencing

The Android 17 kernel branch contains a Pong-specific fix for QCA6490 shared PMU power sequencing.

On the affected startup path, the WLAN PCIe endpoint may fail to respond when `WLAN_EN` is asserted while `BT_EN` remains low.

The fix:

1. temporarily asserts `BT_EN` when necessary during WLAN power-up;
2. allows the shared PMU/AON path to initialize;
3. asserts `WLAN_EN`;
4. releases the temporary `BT_EN` assertion after WLAN probe;
5. preserves `BT_EN` when Bluetooth is actually powered.

The implementation exposes Bluetooth power state to CNSS2 so temporary bootstrap ownership can be released safely.

The public patch passes `checkpatch.pl` with:

```text
0 errors, 0 warnings
```

The cleaned Android 17 source tree was also successfully built after applying the final kernel patch.

## Other device-tree changes

The `lineage-24.0` branch also contains Android 17 bring-up adjustments including:

- both historical HIDL 2.3 and current AIDL fingerprint implementations;
- shipping API level aligned with the Nothing Phone (2) launch API level (`33`);
- Android 17-compatible SELinux Treble labeling configuration;
- separate normal and recovery init modules;
- updated UDFPS enrollment progress geometry;
- Android 17 WFD blob compatibility fixups.

## Clean installs need `formattable`

`/data` and `/metadata` carry `formattable`, as in the stock fstab. On a clean install vold creates the
metadata encryption key and formats `/data` through the encrypted mapper; without the flag the first
boot ends in `init_user0_failed`. A failed mount of existing data can therefore format it, exactly as on
stock firmware: keep a backup before updates.

## Building

### Host preparation

Use an x86-64 Linux host, a case-sensitive filesystem, Bash, Git, Git LFS, Python 3
and the Google `repo` launcher. Follow the official
[Android host setup](https://source.android.com/docs/setup/start/initializing) and
[hardware requirements](https://source.android.com/docs/setup/start/requirements).
The audited build host uses CachyOS; distro-specific package names differ.
Install your distro's Android build dependencies before syncing. The tree includes
its Java and Clang prebuilts; do not substitute a host compiler for the pinned kernel compiler.

For Ubuntu, the AOSP host package list plus the tools used in this guide is:

```bash
sudo apt-get update
sudo apt-get install git-core gnupg flex bison build-essential zip curl \
  zlib1g-dev libc6-dev-i386 x11proto-core-dev libx11-dev lib32z1-dev \
  libgl1-mesa-dev libxml2-utils xsltproc unzip fontconfig \
  git-lfs python3 repo
```

AOSP currently recommends at least 400 GB free disk space and 64 GB RAM.
Allow additional space for retained outputs and caches. These are upstream host
recommendations, not a measured minimum for Pong.

Check the tools before continuing:

```bash
git --version
git lfs version
python3 --version
repo version
```

### Recommended: reproduce the captured source state

Use a **new, empty source directory**. Keep the support checkout next to it:
the pinned device commit predates these instructions and does not contain the new
manifest/patch files. The separate checkout prevents them disappearing during sync.

```bash
mkdir -p pong-build
cd pong-build
git clone --branch lineage-24.0 --single-branch \
  https://github.com/Szmazwidi/android_device_nothing_Pong.git pong-build-support
# Record this commit alongside build artifacts; it identifies this manifest/patch bundle.
git -C pong-build-support rev-parse HEAD
mkdir android17
cd android17
repo init -u "$(cd ../pong-build-support && pwd)" -b lineage-24.0 \
  -m manifests/pong-a17-full-known-good.xml --git-lfs --no-clone-bundle
repo sync -c -j4 --fail-fast
```

This full manifest is standalone: **do not add any Pong local manifest** to it.
All fetch URLs are absolute public URLs. Avoid shallow history for the snapshot:
some pinned revisions are older than the latest branch tip.

Download LFS objects for every project that uses them, then verify the vendor blobs:

```bash
repo forall -c '
  lfs_files=$(git lfs ls-files) || exit 1
  if [ -n "$lfs_files" ]; then
    git lfs pull && git lfs fsck || exit 1
  fi
'
git -C vendor/nothing/Pong lfs ls-files
git -C vendor/nothing/Pong lfs fsck
```

The vendor repository contains six LFS-managed camera libraries. Entries in
`git lfs ls-files` must have `*` (materialized content), not `-` (pointer files).
A successful Git checkout with unresolved LFS pointers is insufficient for building.
Do not set `GIT_LFS_SKIP_SMUDGE=1` unless you subsequently fetch and check out the objects.

Apply the captured local changes before selecting the target:

```bash
python3 ../pong-build-support/manifests/apply-snapshot.py --check
python3 ../pong-build-support/manifests/apply-snapshot.py
```

The helper checks all affected project HEADs, patch checksums and file contents
before writing. It accepts an already fully applied bundle and refuses unexpected
or partly applied changes. It does not commit changes. Keep these patches after
sync; they are part of this source snapshot.

### Select the product and build

From the Android source root, after syncing and applying the snapshot patches:

```bash
source build/envsetup.sh
lunch lineage_Pong cp2a userdebug
m bacon
```

`source build/envsetup.sh` runs the device's `vendorsetup.sh`, which reconstructs
`vendor/nothing/Pong/proprietary/vendor/lib64/libhyperzoom.arcsoft.so` from the
tracked `.part*` files. Do not bypass this step. The legacy lunch syntax
`lunch lineage_Pong-cp2a-userdebug` is also supported by the audited build system.

Outputs are under `out/target/product/Pong/`, including the LineageOS ZIP.
Development image targets are `m bootimage vendorbootimage dtboimage`.
Save the build log, support checkout commit, resolved manifest and patch bundle
with your outputs. A manifest records commits, not uncommitted patches:

```bash
repo manifest -r -o out/pong-build-resolved.xml
repo status > out/pong-build-status.txt
```

The snapshot captures the audited source state; it is not a claim of byte-identical
ZIP reproduction. Timestamps, signing keys, host environment and build options
also affect outputs. This packaging has not yet been tested by a new full clean build.

### Tracking branches for development

For a separate fresh checkout that follows upstream updates:

```bash
mkdir android17-current
cd android17-current
repo init -u https://github.com/LineageOS/android.git -b lineage-24.0 \
  --git-lfs --no-clone-bundle
mkdir -p .repo/local_manifests
curl --fail --location \
  https://raw.githubusercontent.com/Szmazwidi/android_device_nothing_Pong/lineage-24.0/manifests/pong-a17.xml \
  -o .repo/local_manifests/pong.xml
repo sync -c -j4 --fail-fast
```

Run the LFS steps above. This mode is for development, and is not the known-good
source recipe. The platform fixes captured above may need rebasing as branches
advance; the snapshot helper deliberately refuses different project revisions.
The nine-project pinned overlay can be used instead by downloading
`pong-a17-known-good.xml` into the same `.repo/local_manifests/pong.xml` filename,
but it still does not pin the platform or replace the full snapshot procedure.

For an existing checkout, review `.repo/local_manifests/` before migration. Do not
install these alongside an older `pong.xml` or a generated `roomservice.xml` that
already declares these paths. Preserve local changes; use a fresh directory when
switching between this snapshot and tracking branches. Do not use `--force-sync`
as a routine fix for duplicate projects or changed remotes.

## Firmware and proprietary files

This tree relies on proprietary Nothing, Qualcomm and Goodix components.

The associated vendor repository contains the proprietary files used by the current Android 17 bring-up.

A precise minimum stock firmware requirement is not documented here yet. Use a firmware/vendor base compatible with the proprietary files referenced by the current tree.

## Known notes and limitations

This is a community Android 17 bring-up and should not be treated as an official LineageOS release.

The `pong-6.18` fingerprint selection is AIDL. The older HIDL enrollment result and the current AIDL build/runtime qualification must be distinguished; see the fingerprint section above.

Further runtime testing may reveal issues outside the functionality tested during the current bring-up.

## AI-assisted development

Parts of the Android 17 bring-up and some of the patches in this repository were developed with assistance from **OpenAI's ChatGPT (GPT-5.6 Sol)**.

AI assistance was used as an engineering tool for:

- source-code analysis;
- log analysis;
- debugging;
- comparing implementation paths;
- patch review;
- suggesting and refining code changes.

Changes were **not accepted or published blindly**.

The maintainer reviewed the resulting modifications, built the source and, where applicable, tested the relevant behavior on actual Nothing Phone (2) hardware.

Debugging conclusions were additionally checked against available source code, runtime logs, binary behavior, hashes, build results and controlled A/B tests where practical.

> **AI-assisted. Build, compatibility, hardware and maintainer-review status are recorded per change.**

LLM assistance is treated here as another engineering and debugging tool, not as a substitute for technical review or validation.

## Upstream and credits

This work builds on the existing Nothing Phone (2) development trees and the work of their maintainers and contributors.

Credits include:

- Pong-Development
- LineageOS
- Nothing Phone (2) device developers and contributors
- Android and Linux kernel contributors

The repositories under `Szmazwidi` are maintained as GitHub forks of their respective Pong-Development repositories so that upstream history and attribution remain intact.

## Contributions and bug reports

Technical review, bug reports and patches are welcome.

Useful bug reports should include, where applicable:

- exact source revision / commit;
- Android build version;
- relevant `logcat`;
- relevant kernel logs;
- clear reproduction steps.

Please avoid reporting an issue solely because LLM assistance was used during development. Reproducible failures, technical criticism, code review and better implementations are welcome.
