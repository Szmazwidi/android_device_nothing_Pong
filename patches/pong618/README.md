# Pong source changes

Check out the indicated base commit inside each Android project. Inspect
the matching file in current/ and run git apply --check before applying
it. For the BootControl mailbox use git am on a clean checkout to keep
its author. Vendor metadata expects the matching device inputs. Use only
files you are entitled to use. The device changes are already in this tree.

The [index](index.json) contains SHA-256 digests of the patches and each
replayed file. Replay of the current set was checked against the working
sources. Some changes are tests or host tools. Individual archive entries
can overlap, supersede each other or have failed on hardware. Never apply
the archive as a series. Published historical branch tips are retained
by commit or under archive/ tags.

| Project | Base | Files |
| --- | --- | ---: |
| [bootable/recovery](current/bootable_recovery.patch) | 1cdebe4061372e9abb5dc738002ad6c707f7c534 | 10 |
| [build/make](current/build_make.patch) | 90d006387398ae6899145e6531a304500cfa0f70 | 1 |
| [external/toybox](current/external_toybox.patch) | 962f9d0777975da7dd508bbb8db9a09715b1f692 | 1 |
| [frameworks/av](current/frameworks_av.patch) | ae8bda2e78587e102674a90c4f473c5653c863dd | 14 |
| [frameworks/base](current/frameworks_base.patch) | d544295f8ee9eaf83fb3dbc32aee11d496712b9b | 9 |
| [frameworks/native](current/frameworks_native.patch) | 2366c0f273df2d37a667e96c1c267d3459bf4568 | 4 |
| [hardware/dolby](current/hardware_dolby.patch) | 0bae4ceb87b2d3ff0bf66c592b964c0380d1c99a | 2 |
| [hardware/google/pixel](current/hardware_google_pixel.patch) | 8bd3c71cf2be40cfbe8f5a4b9bf5574ee9fbc624 | 3 |
| [hardware/lineage/interfaces](current/hardware_lineage_interfaces.patch) | 35a8a23815eb3fdca81714208211ed6bd133c1ea | 15 |
| [hardware/qcom-caf/bootctrl](current/hardware_qcom-caf_bootctrl.mbox) | 25092672e644459db328b43fd1c7c57cbff65c91 | 1 |
| [lineage-sdk](current/lineage-sdk.patch) | 501bc2129ccd4091a0c65545212ec857ef38d722 | 1 |
| [packages/apps/Aperture](current/packages_apps_Aperture.patch) | 4114d9387aae5509534bee29776edbc934c64c24 | 19 |
| [packages/apps/Launcher3](current/packages_apps_Launcher3.patch) | b6d85347b5b85780265aca1d0044988a5f9d13dd | 1 |
| [prebuilts/extract-tools](current/prebuilts_extract-tools.patch) | aaeb969a477321411279c03799f45ae9f94f770b | 1 |
| [system/core](current/system_core.patch) | 65d661b1a536701e8b118be4e9728d7b5ca727c9 | 2 |
| [system/extras](current/system_extras.patch) | 378b92d7f4511cb3f23a34fecc694b9704530374 | 1 |
| [system/fs/fs_mgr](current/system_fs_fs_mgr.patch) | b1dd5c6ccee0aa3019020925204ed72942a822be | 3 |
| [system/media](current/system_media.patch) | f150131cfd6d8dacecf86a3e0cded02d249296a4 | 2 |
| [vendor/nothing/Pong](current/vendor_nothing_Pong-metadata.patch) | a3ad1dc26bdba7438b7251678e4fd2e26214b50c | 3 |
| [vendor/qcom/opensource/healthd-ext](current/vendor_qcom_opensource_healthd-ext.patch) | 9bdd090e6b5797d339e96b060c03412f36993554 | 1 |

## Optional Ultra HDR correction

The [sRGB output patch](optional/external_libultrahdr.patch) applies to
`external/libultrahdr` at `4a5906659019f5b73b211759d0bfca0375fc6300`.
Use `git apply --check` there before applying it. Build the Android
`libultrahdr` and `ultrahdr_unit_test` targets together. This patch is
separate from the default set in `index.json`.

A native JPEG/R decode requested as RGBA8888 with sRGB transfer can
return the expected pixels with an unspecified transfer. Preserve the
requested transfer when copying the SDR rendition. The local change
extends the existing encode/decode tests to check the descriptor.
The original Apache-2.0 notices and gain map license remain in effect.
Harish Mahendrakar imported Google libultrahdr revision
`d52a0d13814ca399fc8a07e23de1d2c63f0e8404` into the Android base.

In ARM64 QEMU the original library matched the binary in build 311.
All 36 added assertions reproduced the missing tag before the change.
All 101 selected CPU tests passed after it. The shared library returned
identical pixels and gain maps in 300 comparisons. Android BitmapFactory
and ImageDecoder use Skia to extract gain maps. Display composition
and panel luminance require separate hardware measurements.

## Optional gain map copy fix

The [software bitmap copy patch](optional/frameworks_base_gainmap.patch)
applies to `frameworks/base` at
`d544295f8ee9eaf83fb3dbc32aee11d496712b9b`. Apply the current framework
patch first. Check this optional patch with `git apply --check` in the
same project before applying it. Build `libhwui` and run
`atest FrameworksCoreTests:android.graphics.BitmapTest#testCopyPreservesGainmapFormat`
on the resulting system. The set in `index.json` remains unchanged.

The destination config passed to Bitmap.copy describes the base image.
A single channel gain map stores values in alpha. Treating it as an RGBA
map makes Skia sample zero RGB values. Use the source layer's own color
type for the independent software copy. Retain the AOSP Apache-2.0
notices and Sally Qi's original gain map support in
`de6041b9a5b983307faeea7efbed1a5b81eddc32`.

On build 311 the original API lost gain values in 24 of 30 JPEG and
24 of 30 PNG round trips after copying to ARGB_8888. Copying the layer
separately with the public API restored all samples. The Android ARM64
library was rebuilt locally and the new test compiled. In QEMU the
selected copy calls and CPU Skia matched all 375 reference frames with
the change. Hardware qualification of the patched framework and panel
measurements are pending.

## Optional Skia pixel accessors

For Android external/skia at 508606366e71a3daa933a4e08bc49b84e387ec18,
use these patches in order. The existing libskia_skcms build change in
the manifest is independent. Check and apply each file with Git in
external/skia before moving on to the next. To undo, reverse that order.

1. [Integer channels](optional/skia/01-getcolor.patch) by Nicolette Prevost.
   The resulting SkPixmap.cpp matches
   [Skia 30682716](https://github.com/google/skia/commit/306827161636ecd9fe6bb60eb113e67dc1a67cc5).
2. [Float channels](optional/skia/02-getcolor4f.patch) by Christopher Cameron.
   Only the getColor4f hunk from
   [Skia 50337a6a](https://github.com/google/skia/commit/50337a6a8f51e6cce9116a275b6db4812e451696)
   is needed. It fixes RGBA_1010102 while keeping BGRA in its original order.
3. [Premultiplied RGBA_10x6 and a CPU test](optional/skia/03-10x6-premul.patch)
   are local to Pong. Undo premultiplication before quantizing the channels.
   Run the Skia CPU test GetColorPackedChannels and the existing GetColor test.

The [source record](optional/skia/SOURCES.json) preserves both upstream
messages and authors. Keep the [Skia license](optional/skia/LICENSE) with
redistributions. The [standalone regression](optional/skia/channels.cpp)
uses the same include root and static Skia build as HWUI. Build it as a
CPU executable with a matching Skia configuration. A successful run ends
with the line _PIXEL_ERRORS 0_.

The ARM64 CPU run covered 45,824 pixels in nine layouts, including alpha
and padding controls. The 27 original Skia CPU tests and the added test
passed. Each variant keeps Android readPixels results stable. Rebuild
consumers of the static library when integrating. The host checks cover
the libhwui build and CPU behavior. Physical display testing is pending.
The default Android patch sets stay unchanged.

## Compiler and CameraX

For the Android 17 manifest with platform/prebuilts/r8, use
[current/prebuilts_r8.xml](current/prebuilts_r8.xml) as a local manifest
extension. It pins the AOSP tool and wrappers together. Apply the updated
Aperture patch on its listed base. Keep the synchronized CameraX observer
constructor separate from the caller's monitor ranges.

## Provenance and limits

- Ghosuto contributed the prime frequency, ADPF and uclamp priority
  changes. The first two commits are parents of this tree. The third
  is an unchanged import from 562032c12b8012709f0536e000d8b86f41e73957.
  Local adaptations use 8095077abe0fb897766d7a8fc234f6783404c527 and the
  Cape include at 2d6fe8ec25b1ed983473affcc75a6e34d139a06f as references.
- The camera extraction changes adapt
  [paulblazer15's implementation](https://github.com/paulblazer15/device_nothing_Pong/commit/a4400b42b1bae22b0b2436bc832efbf137061489).
  CameraX source changes retain the AOSP notice and local adaptation notes.
- The Dolby service is based on the source integration by
  [inferno0230](https://github.com/sony-nagara/proprietary_vendor_sony_extras/commit/44f946198589ea620792c6f95f4f25955d3c5362).
  Compare [sreelekshman's source wrapper](https://github.com/sreelekshman/hardware_dolby/commit/ec355861d91ade78e8126d586445c06a73c7dcb0).
- Use the three current patches for hardware/dolby, frameworks/av and
  prebuilts/extract-tools together. The Soong rules handle the two v33
  dependencies in the output directory. They require the original
  locally supplied inputs. The [old experiment](archive/B01/lineage-246/dolby-link-246.patch)
  and lab preparation tool predate this change. Do not layer them on top.
  See the [Realme compatibility reference](https://github.com/GADGETN1K/android_device_realme_RMX3511/commit/32cbe8b31435050312c9a3d63227406d699a9fe9).
  The public MediaCodec path on 258 passed 24 stereo PCM16 runs with
  AC-3 and E-AC-3 in MP4 and MKV, including both EOS forms and the tail.
  This result does not qualify 5.1, Atmos or AC-4.
- Archive mailboxes retain upstream author and sign-off fields. Plain
  diffs retain the original file notices where present. Some historical
  inputs lack author metadata. Packaging does not reassign authorship.
