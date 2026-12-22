# Optional clock setup for direct sensor channels

Pong's uncalibrated gyroscope sometimes delivered three timestamps on
the ARM counter time base before switching to Android elapsed time.
On build 302 this produced a backwards jump of about 14 seconds in
three of eight repeated VERY_FAST runs. The measured offset changed
across boots.

The adapter measures the difference between CLOCK_BOOTTIME and the
ARM counter before each structured stream request. It sends this
offset to the same channel first. If measurement or the offset update
fails, the start returns an error. Stop requests and subsequent OEM
updates pass through. The vendor transport still owns the channels.

The wire format follows the [QTI structured direct-channel
protocol](https://github.com/qualcomm/sensinghub/blob/32d44975332769f62cd6ce068a4a3add66f324e3/apis/proto/sns_direct_channel.proto).
The implementation is specific to the pinned 64-bit Pong SSC client.

## Selecting the trial

The default build keeps the original vendor client. To opt in, use a
separate device checkout with matching, lawfully obtained vendor files.
Run these commands from the root of that device checkout.

```sh
git apply --check sensors/direct-clock/enable-for-extraction.patch
git apply sensors/direct-clock/enable-for-extraction.patch
```

Run the usual LineageOS vendor extraction for this checkout. Regenerate
the vendor build files as part of extraction. Use the resulting files
for this profile. Reapplying the baseline vendor metadata afterwards
would select the original dependency. Confirm the SSC client depends
on `libpong_sns_clock.so` and the vendor partition still includes
`libsns_direct_channel_stub.so`. The latter stays unchanged.

To return to the baseline, use the original device and vendor checkouts
and their separate output directory. Reversing the source patch alone
leaves an already generated vendor tree unchanged.

## Evidence and limits

The adapter reproduced the ARM64 library from the 326 trial. The actual
library ran with an in-memory endpoint on Android userspace in QEMU,
including a Linux 6.18.66 guest with a 19.2 MHz timer. Tests covered
reconfiguration on live channels, concurrent clients, stop, missing
transport, and failures during offset updates and stream requests.

On hardware repeat all 14 sensor and rate combinations, cold starts
and reconfiguration of the uncalibrated gyroscope at VERY_FAST. Check
the first samples, stop, suspend and resume, and service resource counts.
The device test of the clock reader alone did not exercise a live stream.
