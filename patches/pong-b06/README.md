**Historical instructions.** This tree already integrates the sensor and vibrator sources. Do not reapply this patch.

# Pong sensor and RichTap lifecycle patch

Apply the archived patch from the device tree root with `git apply --check patches/pong-b06/02-sensor-lifecycle.patch` and then `git apply patches/pong-b06/02-sensor-lifecycle.patch`. The four input files match this branch's parent. Build both sensor translation units against the same Sensor.h. The production sub-HAL and RichTap service were linked and exercised on Pong. Five sensor streams delivered events, three delivered flush completions, and RichTap completed and cancelled effects. Per-event native wake-lock attribution remains open.

The patch is a byte-for-byte export from the Pong offline V11 device integration (step 02), which carries the V2 sensor-lifecycle batch forward. The archive identifies no individual author for the patch. The Git commit records its publication. The underlying sensor and vibrator sources retain their original AOSP and LineageOS notices and device-tree history. The integration leaves its original patch bytes intact.

* Archive reference tree: `21b50a2352bd6203452ab57f201551a86c60b08e`
* Build reference tree: `a27280b993d624cd38c20d549880f4dda3141d50`
* Device-tree preimage also verified at: `14124d84f2f8e498cc84ed6cf244515fc1bc7322`
* Patch SHA-256: `708c4607ce670e7e703cc3ab5ef808c242db99357c45995414aeaa72bc991374`

| Qualified source | SHA-256 after applying |
| --- | --- |
| `sensors/Sensor.cpp` | `fa192f0bb8cafd43c015e0f12ab50bb6fab28e12293d67dea2cc480ea9925378` |
| `sensors/Sensor.h` | `ef9ad7418678fc919b6b341b353606e3eeeacc83fdf6a059ed59a8dce79be3a2` |
| `sensors/SensorsSubHal.cpp` | `eb857cb3075746a55fd607b30698cb4336cccabbe14b0c46ab4b07f9610d62cd` |
| `vibrator/Vibrator.cpp` | `dd5dfc002d92edc186dda6541b5a554e45dbbb4a70d07c7b46e93c898498da6c` |
