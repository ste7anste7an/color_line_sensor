# Four-detector color line sensor

CH32V203C8 firmware 1.6 and a local Web Serial dashboard, adapted from
`../line_sensor/firmware/i2c_ur_web`. This is a **new color-sensor protocol**;
it does not emulate the old eight-channel line-sensor commands.

## Wiring

| Function | Pin |
|---|---|
| Four WS2812 / NeoPixel RGB LEDs, GRB at 800 kHz | PB11 → first LED DIN |
| Detectors S1–S4, left to right | PA0, PA1, PA2, PA3 (A0–A3) |
| I²C slave, address `0x33` | PB7 SDA, PB6 SCL |
| UART uRemote, 115200, 8N1 | PA9 TX, PA10 RX |
| Native USB CDC uRemote | PA11 D−, PA12 D+ |

Use common ground. Analogue inputs and UART/I²C signals must remain within the
MCU's 3.3 V range. Supply pixels appropriately; use a logic level shifter if
needed for reliable DIN reception with the chosen LED supply. Detectors must
be analogue voltage outputs. The firmware assumes voltage rises with light;
the dashboard can reverse this for detectors with the opposite polarity.

All four pixels show the **same illumination**, with no status animations that
would disturb a measurement. Assumes GRB RGB pixels; RGBW parts need a different
pixel type. S1/PA0 is the leftmost detector for position calculation.

## Build and flash

Open this folder in PlatformIO, or run:

```sh
pio run
```

Release files are generated in `firmware/`:

- `color_sensor.uf2`: application for the reference project's installed UF2 bootloader.
- `color_sensor.bin`: application binary at `0x08001000`.
- `color_sensor.elf`: symbols and load addresses for debugging/programming.

The first 4 KiB are reserved for the existing bootloader. Do not flash the BIN
at `0x08000000`. No bootloader is included here. A board without that bootloader
needs the matching bootloader installed separately or a different linker setup.
This firmware has **not been flashed onto or verified against physical hardware**.

The PlatformIO environment is `ch32_color_i2c_ur_web`. The local validation used
platform-ch32v `f1ae11c`, OpenWCH framework `9cde8bf`, NeoPixel 1.15.5 and TinyUSB
3.7.7. The latter two libraries are vendored in `lib/` along with uRemote.

## Dashboard

```sh
python3 -m http.server 8000 --directory web
```

Run that command from the project root. If already inside `web/`, use
`python3 -m http.server 8000` instead.

Visit **http://localhost:8000** in desktop Chrome or Edge, then click **Connect
sensor** and choose the USB CDC device or UART adapter. Both carry the same
framed uRemote protocol. Close other serial clients before connecting.
The dashboard needs no npm installation, internet connection, or cloud hosting.
**Try demo** shows simulated readings and disables device mutations.

Controls include mode, fixed LED color, settle time, measurement window, off delay, averaging,
polarity, ambient subtraction, smoothing, color classification thresholds,
target line color, calibration, flash save/load, and CSV export. Edits require
an Apply button; changes remain in RAM until **Save to flash**.
The dashboard is intended to be the sole settings controller while open;
reload/reconnect to synchronize settings changed by another transport.
CSV keeps the most recent 10,000 displayed frames, with a `source` column that
marks simulated demo data.

## Taught color samples and Orange (firmware 1.6)

Orange is now a separate label/target, **9**; existing labels 0–8 retain their IDs.
The initial sample described as yellow was subsequently confirmed by the user as
**light orange**. USB recordings showed normalized RGB around R=145–177,
G=14–22, B=0. The old 65% secondary-channel rule necessarily called it red;
red samples instead had G=B=0. Changing every yellow boundary would have been
misleading for this sample, so the firmware now supports measured material references.

After RGB black/white calibration, use **RGB color samples** in the dashboard:

1. Hold the actual red, orange, yellow or other chromatic surface under all four
   detectors at the calibrated working height. Choose its correct label.
2. Click **Teach selected color** and hold still for 16 complete RGB scans.
3. Repeat for similar colors you want to distinguish (for example red and orange).
4. Test recognition, then click **Save color samples to flash**.

The dashboard uses unsmoothed calibrated spectral data, averages each detector's
RGB triple, and normalizes its largest channel to 255. Teaching cannot replace
black/white calibration. Too-dark or neutral samples are rejected. Firmware
stores a separate triple per detector/color, with samples for red, green, blue,
yellow, cyan, magenta and orange. Clear taught colors resets these samples in RAM.

With taught samples active, classification uses the nearest normalized RGB
reference, using measured references where available and ideal references for
untaught colors. Black/white and neutral checks still run first. Equal nearest
matches return Unknown. Distant samples fall back to standard rules. A chromatic
line target must also win classification to avoid matching a nearby taught color.
Two taught classes whose references differ by ≤8 total RGB counts on any detector
are rejected as overlapping. This detects samples the current optics cannot
reliably separate; it is not a guarantee of accuracy for unseen materials.

Successful black/white recaptures, or optics/polarity changes that clear calibration,
also invalidate taught samples. They can then be taught again with the new scaling.
Color samples and settings save together in flash. Existing COL2/COL3 settings,
RGB references and fixed sweep profiles are migrated without learned samples.

The recorded red/light-orange references are in
`diagnostics/color-sample-references.json`. They were **not written to the device**.
If the calibration is unchanged after flashing 1.6, they can be imported without
repositioning the samples:

```sh
python3 library/load_color_samples.py diagnostics/color-sample-references.json --port /dev/cu.usbmodem3101
```

The helper refuses a mismatched RGB calibration. It applies in RAM unless given
`--save`; the dashboard's Save button is another explicit way to persist them.
Regression tests replay all distinct RGB vectors from both USB recordings:
light orange resolves to Orange and red remains Red. No actual true-yellow or
other orange sample was available for hardware verification in that session.

## Fixed-mode moving-line calibration (firmware 1.5)

1. Choose the desired fixed illumination color and apply any optics/timing changes.
2. Click **Start fixed sweep**. The dashboard selects fixed mode and BLACK target.
3. Move the detector row across the black line and white background several times
   at the normal working height. Each detector must see both surfaces; they do
   **not** need to cover black simultaneously.
4. Watch the per-detector minimum, maximum and coverage indicators. Once all four
   have recorded a range, click **Finish sweep**.
5. The main fixed-mode readings now show **black = 0, white = 255**. Raw illuminated
   ADC values remain available beneath them. Click **Save fixed calibration to flash**
   to persist the profiles and settings across resets.

Each illumination color has an independent profile of four min/max pairs. The
firmware samples continuously until Finish or Cancel; there is no fixed duration.
At least 16 complete fixed frames and a range greater than 8 ADC counts on every
channel are required. At Finish, detector polarity is inferred from the on/off
response (at least 16 significant votes and 75% agreement). Weak/stuck channels,
short captures and inconsistent polarity reject the entire candidate; previous
profiles remain active. **Cancel sweep** also retains the previous calibration.
Min/max use the full observed range, so avoid lifting the sensor, changing the
working height or creating outliers during a sweep. Extra passes improve surface
coverage but do not filter out spikes.

Profiles store native response bounds: signed on−off ADC counts with ambient
subtraction enabled, or illuminated ADC counts without it. The normalized value is
clamped `255 * (value − min) / (max − min)`, inverted for falling-voltage detectors
so white stays 255. BLACK line scores use `255 − normalized`; bright-line targets
use normalized values. Timing, averaging, ambient or polarity configuration
changes invalidate profiles. A polarity correction at Finish clears incompatible
RGB/other fixed references before installing the new profile. Changing only the
mode or illumination color preserves profiles.

Sweep calibration is separate from RGB surface calibration. It calibrates the
selected fixed illumination only and does not claim to calibrate all RGB colors.
If no fixed sweep profile exists, fixed scores can still use a complete RGB
black/white reference for that selected illumination. `clear_calibration` clears
both families of references. Successful sweep completion changes RAM only;
Save to flash is explicit.

## Fixed-mode scoring correction in firmware 1.4

A USB test on user-confirmed white and S4-over-black positions showed S4 red ADC
means of 1794 and 3171 respectively: the physical channel works. Firmware 1.3
ignored per-detector references in fixed-mode scoring when ambient subtraction
was enabled, so S4 was marked as black on both surfaces with the default threshold.
Version 1.4 samples the off phase in both modes and applies per-detector calibration
to line scores in the same response domain. Raw ADC values remain unmodified.
See [the S4 report](diagnostics/S4-check.md) for measurements and calibration advice.

## Timing correction in firmware 1.3

Serial measurements on the physical sensor found firmware 1.2 completing fixed
cycles in about 2 ms despite 3 ms settle + 1 ms measurement + 3 ms off settings.
The installed OpenWCH core's `micros()` runs backward inside each millisecond.
Version 1.3 uses a project-local monotonic SysTick clock for both acquisition and
NeoPixel latch timing, without changing the global framework installation.
Recalibrate after updating, because the old references used incorrect timing.
The measured data and diagnosis are in [diagnostics/README.md](diagnostics/README.md).
That report records the original 1.2 diagnosis. Subsequent USB checks on 1.3
confirmed stable ADC readings and an RGB cycle of about 25.8 ms, consistent with
the configured timing plus overhead; see the S4 report.

## Measurement modes

Both modes now use **100% illumination pulses**, never intermediate channel
brightness. Each active LED channel is exactly 255; inactive channels are 0.
All four pixels switch together. A pulse follows this sequence:

1. Switch on the selected color at full intensity.
2. Wait the settle time plus 300 µs for the LED latch.
3. Average the four ADC inputs throughout the configurable measurement window.
4. Switch all pixels off immediately after the illuminated measurements.
5. Wait the off delay plus 300 µs for the off-frame latch.
6. Sample the dark ADC values for diagnostics (both modes), subtract them if enabled,
   then start the next pulse.

**Fixed (`0`):** repeats the same red (`0`), green (`1`), or blue (`2`) pulse.
Returns four unmodified 12-bit ADC voltages, 0–4095, taken while illuminated.
The selected color remains fixed, but the pixels switch fully off between reads.
RGB outputs and color labels are invalid/zero in this mode. Choose a color that
gives the best contrast for your known line. Target BLACK means a dark line;
all other target choices mean a bright line under that light.

**RGB (`1`):** pulses **red → off → green → off → blue → off**, always at full
channel intensity. All detectors are sampled under each light; results are
published together after the blue pulse and its off interval. `get_rgb` gives
12 bytes in sensor-major order: R1,G1,B1, R2,G2,B2, R3,G3,B3, R4,G4,B4.
`get_spectral` gives the corresponding 12 differential readings as little-endian
uint16. `get_raw` in RGB mode returns the four illuminated ADC voltages from the
completed blue pulse.

The dashboard's **Optics & timing** controls are:

| Control | Default | Range |
|---|---:|---:|
| Settle time | 3000 µs | 500–50000 µs |
| Measurement window | 1000 µs | 100–50000 µs |
| Off delay after each pulse | 3000 µs | 100–50000 µs |
| Minimum ADC samples | 4 | 1–32 |

During the illuminated measurement window, the firmware repeatedly reads all
four ADCs and averages every set. A conversion is discarded after each mux
switch. At least the configured minimum number of sets is collected; this can
extend a short window. Serial parsing and timing are cooperative, without
blocking delays. Off and measurement times are minimums, not precise deadlines:
ADC conversions, serial replies, I²C servicing and flash operations add overhead.
The total on time includes settling, measurement and latch overhead. Use the
ratio of on/off time to control average light output instead of fractional
NeoPixel brightness. `get_status` reports actual completed frame duration.
The default RGB scan takes at least three complete pulse cycles. Tune settling
and the window to the detector response on the physical board.

Both modes record a fresh dark reading after **each pulse's off delay**, averaging
the configured minimum ADC samples. Ambient subtraction, when enabled, uses
that reading: `max(illuminated − dark, 0)` after optional polarity reversal.
Dark sampling adds ADC overhead to the off interval. Without calibration,
responses map 0–4095 to 0–255. With black/white calibration, each detector/color
maps its own black to 0 and white to 255, with clipping. RGB smoothing is an EMA:
`(new * alpha + previous * (255 − alpha)) / 255`, alpha 1–255. The first frame is
unsmoothed. Fixed-mode **line scores** use the selected color's per-detector
references and the same ambient/polarity response domain as RGB calibration.
The public fixed-mode **raw ADC values remain the unmodified illuminated
voltages**, so electrical sensitivity differences between detectors remain visible.
In fixed mode, `get_spectral` / `get_optics` expose the selected color's response
and on/off values; unused color slots are zero. RGB values/labels stay invalid.

These are reflected-light RGB responses, not a calibrated colorimeter or sRGB
measurement. LED spectra, sensor response, working height, ambient changes,
optical crosstalk, and motion between exposures affect color accuracy. Surface
labels are BLACK, WHITE, RED, GREEN, BLUE, YELLOW, CYAN, MAGENTA, ORANGE, or UNKNOWN.
Without both black and white references, labels stay UNKNOWN; RGB response
values remain available. This prevents weak uncalibrated signals being called black.
Black is determined by the maximum RGB channel, white by the minimum and neutral
margin. Without taught samples, chromatic labels use channels at least 65% of
the maximum, with orange additionally covering a red-dominant low-blue response
whose green is 20–65% of red. Taught references override chromatic boundaries
as described above. Neutral intermediate shades are UNKNOWN. Adjust cutoffs after black/white calibration.

RGB line matching compares normalized RGB with the target primary/secondary
color and suppresses neutral/dark responses. BLACK uses `255 − max(R,G,B)`;
WHITE uses `min(R,G,B)`. Fixed mode uses bright/dark intensity contrast.
Each score above the match threshold contributes `score − threshold` at weights
−1000, −333, +333, +1000. The result is a signed weighted position. Check the
**line-valid flag**: position zero also represents no line. The mask exposes
which detectors matched; it can help recognize crossings. No motor control runs
on the sensor.

## Calibration and non-volatile storage

1. Apply the desired pulse timing and ambient setting. Place a **white** surface
   under all detectors at the final working height; click **Prepare on white**.
   The dashboard enables RGB, clears previous references, checks on/off ADC
   responses, and sets rising/falling detector polarity automatically.
2. Place all detectors over matte **black**; click **Capture black**. Keep still
   until the capture completes (16 scans).
3. Place all detectors over **white**; click **Capture white**. Wait for 16 scans.
4. Inspect the per-channel reference ranges and test the surface colors, then
   click **Save calibration to flash**. Settings and calibration persist together.

Each capture averages **16 complete RGB scans** before validating and replacing
the selected reference. Progress appears in the guided panel; runtime ranges
are shown for all 12 detector/color pairs. Capturing does **not** save
automatically. White must exceed black by more than 8 ADC counts on every
channel. A failed capture preserves existing references and reports error 5.
Configuration writes are rejected during capture.

The table shows **LED on**, **LED off**, signed **on−off**, black, white and
white−black range values. Negative on−off values indicate falling-voltage
detectors; preparation corrects the global polarity when at least three channels
show a meaningful response and at least 75% of responding channels agree. Weak
or mixed signals produce a diagnostic rather than a guessed polarity. Place
white under *all* detectors for this check. Very small ranges amplify noise;
values below 32 are highlighted. Increase settle and off times for slow
detectors, check the working height and wiring if there is little on/off
response, and inspect ADC saturation. Calibration cannot recover a missing
optical response. The panel refreshes progress/diagnostics twice per second.

Changing pulse timing, minimum sample count, ambient subtraction, or detector
polarity clears calibration; a new working height should also be recalibrated.

Runtime references are RAM arrays (`blackRef` and `whiteRef`), each 12 uint16
values. Saving writes **both configuration and calibration to non-volatile
internal flash at `0x0800F000`**. The final **4 KiB erase page** is reserved in
the linker script; application space is `0x08001000`–`0x0800EFFF` (56 KiB).
The record is 210 bytes: `COL4` magic, configuration, RGB/fixed validity flags,
RGB references, signed fixed sweep bounds for all three colors, a taught-color
mask and seven 12-byte color references, and CRC16. Legacy `COL2` records load
with their settings/RGB references; `COL3` additionally retains fixed profiles.
Both migrate without taught colors; the next explicit save writes `COL4`.
No MCU option bytes or bootloader flash are modified.
**Upgrade note:** firmware 1.1 uses configuration schema 2 (20 bytes). Old
`COL1` settings and calibration are intentionally ignored: full-intensity pulses
require fresh black/white calibration. Upgrade the dashboard and firmware
together, recalibrate, then save.

Valid saved values load automatically at startup. Missing, corrupt, or
incompatible records cause safe RAM defaults. `load_config()` explicitly reloads
the saved record and reports error 6 if invalid. `defaults()` resets RAM only;
save afterward to make those defaults permanent. `clear_calibration()` also
changes RAM only. Save is explicit to limit flash wear; unchanged records skip
an erase. A power interruption during save can invalidate the record, in which
case startup uses defaults. This is a single checksummed record, not redundant
power-fail-safe storage. A full-chip erase also removes calibration. App-only
updates confined to the application region preserve it.

## uRemote API (USB and UART)

Framing and typed arguments are identical to the reference project's uRemote
library: length byte, `<$MU`, status/command-length header, command, typed args.
No unsolicited text is emitted on either serial connection. `N` = numeric,
`A` = byte array, `B` = boolean, `S` = string. Successful mutation commands return
`B true`. Invalid commands/arguments return an error frame. All integer byte
arrays below are **little-endian**, with RGB and detector order as above.

| Index | Discovery string from `cmd(index)` | Result / meaning |
|---:|---|---|
| 0 | `all` | A32 coherent sensor packet |
| 1 | `get_config` | A20 configuration |
| 2 | `get_status` | A16 status |
| 3 | `get_rgb` | A12 RGB, check packet validity first |
| 4 | `get_raw` | A8: four uint16 ADC values |
| 5 | `get_spectral` | A24: completed differential RGB scan |
| 6 | `get_scores` | A4: line target match scores 0–255 |
| 7 | `get_calibration` | A48: 12 black uint16, then 12 white uint16 |
| 8 | `get_uid` | A12 chip UID |
| 9 | `get_version` | N major, N minor (`1, 6`) |
| 10 | `test` | S `Color Sensor` |
| 11 | `set_config A` | Apply all 20 config bytes atomically in RAM |
| 12 | `set_mode N` | 0 fixed / 1 RGB |
| 13 | `set_illumination N` | Fixed color 0–2; illumination is always 100% |
| 14 | `calibrate N` | 1 black / 2 white; asynchronous, requires RGB |
| 15 | `save_config` | Save settings **and calibration** to flash |
| 16 | `load_config` | Load settings **and calibration** from flash |
| 17 | `defaults` | Factory settings and cleared calibration in RAM |
| 18 | `clear_calibration` | Clear reference flags/values in RAM |
| 19 | `ncmd` | N command count, currently 30 (includes discovery commands) |
| 20 | `cmd N` | S command name followed by request argument types, index 0–29 |
| 21 | `get_optics` | A48: 12 illuminated uint16 then 12 dark uint16 from the last completed frame (selected color slots only in fixed mode) |
| 22 | `get_cal_status` | A4: pending RGB capture kind, completed scans, required scans (16), result |
| 23 | `calibrate_fixed N` | 1 start fixed sweep, 0 finish/apply, 2 cancel; returns B true on success |
| 24 | `get_fixed_values` | A4 normalized fixed values (black 0, white 255); use validity flags |
| 25 | `get_fixed_cal` | A24 selected-color fixed profile and sweep progress; layout below |
| 26 | `set_color_sample N A` | Label 3–9 and A12 normalized reference bytes, four RGB triples; requires full RGB calibration |
| 27 | `get_color_sample N` | Label 3–9; A13: valid byte, then 12 reference bytes |
| 28 | `get_color_mask` | A1: taught reference mask, bit0 red … bit6 orange |
| 29 | `clear_color_samples` | Clear taught references in RAM |

For example, `cmd(13)` returns the single string `set_illumination N`;
`cmd(0)` returns `all`. Return types are not included in discovery strings.
Calibration result is 0 idle, 1 collecting, 2 success, 3 failed; pending kind is
0 none, 1 black, 2 white. `get_status` still reports pending kind at byte 3.
The current dashboard requires firmware 1.6 or newer. Configuration schema 2
is unchanged; existing `COL2`/`COL3` settings and references are migrated when loaded.
Use `range(ncmd())` to enumerate. Out-of-range, missing, and invalid indexes
return errors. Separate read commands can refer to different completed frames;
use `all` when you need coherent raw/RGB/labels/position data.

### Sensor packet (`all`, 32 bytes)

| Offset | Bytes | Meaning |
|---:|---:|---|
| 0 | 1 | Mode |
| 1 | 1 | Flags: bit0 sample valid, bit1 RGB valid, bit2 black reference, bit3 white reference, bit4 capture pending, bit5 line valid, bit6 last error, bit7 selected fixed sweep profile valid |
| 2 | 2 | Completed-frame sequence uint16 (wraps) |
| 4 | 8 | Four uint16 raw ADC voltages |
| 12 | 12 | Four RGB uint8 triples |
| 24 | 4 | Color labels: 0 unknown, 1 black, 2 white, 3 red, 4 green, 5 blue, 6 yellow, 7 cyan, 8 magenta, 9 orange |
| 28 | 2 | Signed int16 line position −1000…+1000 |
| 30 | 1 | Active sensor mask, bit0=S1 |
| 31 | 1 | Current illumination phase: 0 red, 1 green, 2 blue, 3 dark |

Mode/settings changes clear measurement validity until a new frame completes.
The phase is the current illumination, while raw/RGB describe the last complete
frame. Check sample age as well as validity when a controller requires fresh data.

### Status (`get_status`, 16 bytes)

Bytes 0–1: major/minor; byte2: last error; byte3: pending operation (0 none, 1 RGB black, 2 RGB white, 3 fixed sweep).
Bytes 4–7: uptime in ms, uint32; 8–11: completed-frame age in ms, uint32
(`0xffffffff` while invalid); 12–15: last completed scan duration in µs, uint32.
Errors: 0 none, 1 invalid command/config, 2 busy, 3 I²C queue overflow/oversized
write, 4 flash failure, 5 calibration range, 6 invalid/missing saved record, 7 overlapping taught color samples.
Successful mutations clear errors; reads leave them available for inspection.

### Fixed sweep status (`get_fixed_cal`, 24 bytes)

| Offset | Bytes | Meaning |
|---:|---:|---|
| 0 | 1 | Status layout version, 1 |
| 1 | 1 | Selected fixed illumination 0 red / 1 green / 2 blue |
| 2 | 1 | Valid profile mask, bit0 red / bit1 green / bit2 blue |
| 3 | 1 | Sweep running (0/1) |
| 4 | 1 | Last result for selected color: 0 idle, 1 collecting, 2 success, 3 failed, 4 cancelled |
| 5 | 1 | Coverage mask; bit i means detector i has >8 ADC counts range and ≥16 samples |
| 6 | 2 | Complete frames collected, uint16 saturating at 65535 |
| 8 | 8 | Four native minima, signed int16 little-endian |
| 16 | 8 | Four native maxima, signed int16 little-endian |

While running or after a failure, bounds describe the candidate sweep. Otherwise
they describe the active profile for that color. Color changes show the new
color's profile and hide another color's last sweep status. Fixed values are valid
only in fixed mode after a completed sample and a valid selected profile (packet
flag bit7), or a complete fallback RGB calibration (bits2 and3). `get_raw` and the
raw fields in `all` continue to return unmodified 12-bit ADC readings. Separate
read commands may describe adjacent frames; use their packet validity/sequence
when coordinating high-rate clients.

Example over uRemote:

```python
sensor.fixed(0)                       # red illumination
sensor.start_fixed_sweep()            # move repeatedly over the line
# ... wait until all four detector ranges have been covered ...
sensor.finish_fixed_sweep()           # applies min/max and detects polarity
print(sensor.fixed_values())          # four values, 0–255
sensor.remote.call('save_config')     # optional explicit persistence
```

While a sweep is active, acquisition settings, RGB captures and flash operations
are rejected as busy. Finish and Cancel remain available. A failed Finish reports
error 5 and leaves previous profiles intact. No motor control is performed.

### Configuration (`get_config` / `set_config`, 20 bytes)

| Offset | Setting | Default / range |
|---:|---|---|
| 0, 1 | Schema version, must be preserved | 2, 0 |
| 2 | Mode | 0 / 0–1 |
| 3 | Fixed illumination | 0 / 0–2 |
| 4 | Reserved full intensity, must be preserved | 255 only |
| 5–6 | Settle µs, uint16 little-endian | 3000 / 500–50000 |
| 7 | Minimum ADC sets per measurement window; dark ADC sets | 4 / 1–32 |
| 8 | RGB ambient subtraction | 1 / 0–1 |
| 9 | Reverse detector polarity | 0 / 0–1 |
| 10 | Target label | 3 / 1–9 |
| 11 | Line score threshold | 100 / 0–255 |
| 12 | Black cutoff | 20 / 0–254 |
| 13 | White cutoff, greater than black | 180 / 1–255 |
| 14 | Neutral RGB margin | 30 / 0–255 |
| 15 | RGB EMA new-sample weight | 255 / 1–255 |
| 16–17 | Measurement window µs, uint16 little-endian | 1000 / 100–50000 |
| 18–19 | Off delay µs, uint16 little-endian | 3000 / 100–50000 |

## I²C API

Slave address `0x33`, 7-bit. Select a register by writing its one-byte address,
then read the specified length. Selection persists. The firmware publishes
cached snapshots so read callbacks do not sample ADC, operate LEDs, or write flash.
A fresh read of register 0 without selecting anything returns the sensor packet.
Use an initial bus rate of 100 kHz and test with the intended controller.

| Register | Read length | Content |
|---:|---:|---|
| `0x00` | 32 | Same packet as `all` |
| `0x01` | 20 | Configuration |
| `0x02` | 16 | Status |
| `0x03` | 24 | Completed response values (selected color only in fixed mode) |
| `0x04` | 4 | Match scores |
| `0x05` | 24 | Black references, 12 uint16 |
| `0x06` | 24 | White references, 12 uint16 |
| `0x07` | 24 | Completed illuminated ADC values, 12 uint16 |
| `0x08` | 24 | Completed dark ADC values, 12 uint16 |
| `0x09` | 4 | RGB calibration progress, same as `get_cal_status` |
| `0x0A` | 4 | Normalized fixed values, same as `get_fixed_values` |
| `0x0B` | 24 | Fixed sweep profile/status, same as `get_fixed_cal` |
| `0x0C` | 1 | Taught color mask |
| `0x20`–`0x26` | 13 | Taught red, green, blue, yellow, cyan, magenta, orange profiles: valid byte + 12 reference bytes |

Write mutations as one transaction, command byte followed by exactly these bytes:

| Command | Payload |
|---:|---|
| `0x10` | Full A20 configuration |
| `0x11` | Mode byte |
| `0x12` | Fixed illumination byte (0–2) |
| `0x13` | Capture kind byte, 1 black / 2 white |
| `0x14` | None: save configuration + calibration |
| `0x15` | None: load saved configuration + calibration |
| `0x16` | None: RAM defaults |
| `0x17` | None: RAM clear RGB and fixed calibration |
| `0x18` | Fixed sweep action byte: 1 start, 0 finish, 2 cancel |
| `0x19` | Color label 3–9, then 12 normalized reference bytes |
| `0x1A` | None: clear taught color samples |

Writes enter a seven-request FIFO and execute from `loop()`. A bus ACK means
queued, not applied. Poll configuration/status to verify a write; allow the main
loop to run before expecting its result. Read selection can use a repeated START;
mutations cannot be assumed to have executed before an immediate repeated START.
On overflow a command can be dropped; status reports error 3. Flash saves pause
sampling and can delay bus servicing, so save while the robot is stopped.

MicroPython example:

```python
import struct, time
from machine import I2C, Pin
bus = I2C(0, scl=Pin(5), sda=Pin(4), freq=100000)  # adapt controller pins
address = 0x33
bus.writeto(address, bytes([0x11, 1]))  # RGB mode
while True:
    bus.writeto(address, b'\x00')
    packet = bus.readfrom(address, 32)
    if packet[1] & 2:
        rgb = [tuple(packet[12+i*3:15+i*3]) for i in range(4)]
        position = struct.unpack('<h', packet[28:30])[0]
        line_found = bool(packet[1] & 32)
        print(rgb, position, line_found)
    time.sleep_ms(20)
```

Desktop Python (USB or UART adapter):

```sh
python3 -m pip install -r library/requirements.txt
python3 library/color_sensor.py /dev/cu.usbmodemXXXX --mode rgb
```

The helper enumerates `ncmd` / `cmd` before reading. To save explicitly:

```python
from color_sensor import ColorSensor
sensor = ColorSensor('/dev/cu.usbmodemXXXX')
print(sensor.commands())
sensor.timing(settle_us=3000, measure_us=1000, off_us=3000)
sensor.remote.call('save_config')
sensor.close()
```

## Verification

```sh
c++ -std=c++17 -Itests/stubs tests/test_firmware.cpp -o /tmp/test-color-firmware
/tmp/test-color-firmware
c++ -std=c++17 -Itests/stubs tests/test_uremote.cpp -o /tmp/test-color-uremote
/tmp/test-color-uremote
c++ -std=c++17 tests/test_clock.cpp -o /tmp/test-color-clock
/tmp/test-color-clock
c++ -std=c++17 -Itests/stubs tests/test_clock_hardware.cpp -o /tmp/test-color-clock-hardware
/tmp/test-color-clock-hardware
node --test tests/web.test.mjs tests/dashboard.test.mjs
pio run
```

Host tests exercise full-intensity pulse order, measurement/off timing, scan
publication, >255 ADC samples per window, 16-scan capture completion, weak-signal
normalization and both detector polarities, failed-reference rollback, command
discovery/argument rejection, I²C deferral, calibration ownership, RGB math, actual
uRemote incremental framing, browser packet decoding, serial errors, applying web timing controls, guided polarity detection, RGB capture/save flow and fixed sweep start/finish/cancel/save.
Sweep tests also cover signed bounds, independent sensor/color profiles, automatic
polarity, rejected incomplete coverage, previous-profile preservation, clipping,
new/legacy flash-record decoding, the recorded red/light-orange regression,
taught-color target separation, and color profile capture/flash persistence.
The firmware compiles for CH32V203C8. Upstream OpenWCH Wire/core warnings remain.
Browser visual verification was unavailable in the execution environment.
Initial serial checks were performed on firmware 1.2; see `diagnostics/`.
The subsequent 1.3 S4 check confirmed stable readings; the subsequent 1.4 moving-line tests are in `diagnostics/moving-line-check.md`.
Firmware 1.6 taught-color recognition is built/host-tested against recorded
USB samples but has not been flashed or measured on hardware in this session.
Hardware ADC polarity/range, optical settling, NeoPixel timing, concurrent USB /
UART / I²C operation, flash persistence and robot tracking remain bench checks.
