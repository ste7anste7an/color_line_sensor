# Moving black-line measurements — 2026-11-29

Two 30-second RGB recordings were collected over USB on firmware 1.4 while the
user moved the detector across a black line on a white background.

## Findings

All four channels, including S4, changed strongly and repeatedly. The order
of crossings reverses on the return sweep, consistent with the expected detector
ordering. S4 is not an unresponsive channel in these tests.

| Channel | Pass 1 blue ADC range | Pass 2 blue ADC range | Pass 2 firmware BLACK score range | Offline estimated crossings, pass 2 |
|---|---:|---:|---:|---:|
| S1 | 1674–2884 | 1691–2887 | 25–118 | 10 |
| S2 | 1079–2500 | 1072–2499 | 18–100 | 10 |
| S3 | 1689–3147 | 1691–3146 | 57–176 | 10 |
| S4 | 1977–3279 | 1972–3276 | 97–197 | 10 |

Raw values are illuminated blue ADC readings (0–4095). Offline crossings use
estimated per-channel normalization and score >100 for at least three recorded
samples; they are inferred intervals, not independently labelled ground truth.

## Configuration issue found

At the beginning, the device was at defaults: no black/white references loaded,
rising-voltage polarity, fixed red selected, and a red line target. These detectors
have falling-voltage responses: LED-off values were approximately 4095 and
illumination lowered the voltages. With the wrong polarity, ambient subtraction
clipped every channel response to zero. Raw on/off ADC values still recorded
the physical crossings, so the first recording could be reprocessed.

For the second recording, falling-voltage polarity and BLACK target were selected
temporarily in RAM, as agreed with the user. There was still no active per-channel
calibration. S2 reached only 100 (strict comparison is >100), while S4 ranged
97–197, hovering close to the threshold on white. These are different electrical
gains, not evidence that S4 fails to see the line.

## Offline calibration check

For each detector/color, dark minus illuminated ADC responses were recomputed
from the logged on/off readings. Per-channel 5th and 95th percentiles were used
as estimated black and white endpoints, then responses mapped to 0–255. All
four channels show repeated line crossings with this normalization.

These endpoints were estimated from moving data. They have not been validated
against stationary black/white references and were **not written to the device**.
The estimated black endpoints can include partly covered sensors on a narrow
line; use them as diagnostics rather than certified surface standards.

For operation, run Prepare on white, capture black with the same black material
covering all four detectors at the final height, capture white, select BLACK
as the target and apply, then Save calibration to flash. Preparation automatically
sets falling polarity. Saving is necessary to retain calibration and target across
power cycles. A narrow line under only one detector is not a valid all-channel
black-reference capture for the current firmware.

## Preservation

Both recordings restored their original configuration and verified calibration
bytes and validity flags unchanged. The original configuration includes the
incorrect default polarity and red target; the temporary correction was reverted
as explicitly agreed. No flash writes, calibration captures or firmware updates
were performed. USB serial was closed after each recording.

Files:

- `s4-moving-line-pass1.json`, `s4-moving-line-pass2.json`: measurements.
- `s4-moving-line-pass1-analysis.json`, `s4-moving-line-pass2-analysis.json`: analysis.
- `s4-moving-line-pass1-response.csv`, `s4-moving-line-pass2-response.csv`: waveforms
  and offline estimated scores for plotting.
