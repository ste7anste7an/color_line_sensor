# Serial stability check — 2026-11-29

Connected device: Color Sensor uRemote on `/dev/cu.usbmodem3101`, firmware 1.2.
Original state: fixed red, 3 ms settle, 1 ms measurement, 3 ms off, inverted
detector polarity, both calibration references present. Sensor placement was
left to the user; measurements assume it remained stationary.

## Fixed red readings (first 12-second recording)

| Detector | Minimum | Maximum | Standard deviation |
|---|---:|---:|---:|
| S1 | 1832 | 2044 | 54.6 |
| S2 | 2092 | 2341 | 69.6 |
| S3 | 2146 | 2285 | 38.1 |
| S4 | 1889 | 1981 | 25.2 |

## Confirmed timing defect

The configured fixed-mode cycle must take at least 7600 µs before ADC /
serial overhead: 3000 settle + 300 latch + 1000 measurement + 3000 off +
300 off latch. Wall time divided by the completed-frame sequence delta measured
**1999.9 µs per frame**. Device status agreed (median 2005.0 µs).
RGB frames took about 6000 µs rather than at least 22800 µs.
Fast and slow host polling both showed the same incorrect timing.

The installed OpenWCH core computes the sub-millisecond fraction as
`(CMP + 1 - CNT) * 1000 / (CMP + 1)`, although SysTick counts upward.
Thus `micros()` decreases inside each millisecond. An unsigned elapsed-time
subtraction then underflows and incorrectly passes the settling/window/delay
checks. The same clock is used by NeoPixel latch timing.

This confirms a firmware timing fault; it does not establish that all observed
noise has that one cause. Fixed raw ADC readings also include ambient light.

## Correction prepared

Firmware 1.3 uses a project-local monotonic SysTick reader for acquisition and
the vendored NeoPixel latch timer. It uses the increasing counter fraction,
retries across a millisecond interrupt, and accounts for an unserviced rollover.
The global PlatformIO framework installation is unchanged. Host tests cover
the old backward-step scenario, millisecond transitions, pending interrupts,
and uint32 wrap. Release binary inspection confirms the corrected function is
linked and the old `getCurrentMicros` function is absent.

The updated UF2 is `../firmware/color_sensor.uf2`. It has **not been flashed**
during these checks, so improvement with the new timing remains to be measured.
Recalibrate black/white after applying the fix: previous references were
captured under the faulty timing.

## Preservation and next check

Only mode and fixed color were temporarily changed. No timing, polarity,
calibration, or flash writes were performed on the connected device.
The complete original configuration was restored in a `finally` block and
calibration bytes plus validity flags were verified unchanged: **True**.
Serial was closed when collection finished.

After flashing 1.3, keep the sensor stationary and rerun:

```sh
python tools/serial_check.py --output diagnostics/serial-stability-after.json
```

Compare cycle durations and per-channel spread. If ambient flicker remains,
test a longer measurement window (for example 10 ms) and adequate settling/off
time, then recalibrate. The acquisition values are minimum times; ADC and
serial service can extend them.

Raw measurements and all stage summaries are in `serial-stability.json`.
