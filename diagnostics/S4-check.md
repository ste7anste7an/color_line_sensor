# S4 USB check — 2026-11-29

Firmware tested on the board: **1.3**. Surface positions were confirmed by the
user: all four detectors on white, followed by S4 over the black line.

## Measured S4 response

| Mode | White raw ADC mean | Black-line raw ADC mean | White line score | Black-line score |
|---|---:|---:|---:|---:|
| rgb | 2167.68 | 3178.45 | 0 | 172.57 |
| red | 1793.67 | 3170.54 | 112 | 198 |
| green | 1920.79 | 3043.17 | 120 | 190 |
| blue | 2169.4 | 3178.93 | 135.99 | 198.27 |

RGB raw ADC is the blue-illuminated reading. All scores are the measured
BLACK target scores, with threshold 100. In RGB, S4 was active in 100% of
black-line samples and 0% of white samples. Fixed red/green/blue incorrectly
marked S4 active on white as well as black.

S4 red noise was about 1 ADC count standard deviation in each position. The
large white/black change rules out a stuck ADC input for this test. It does not
rule out every possible mechanical or optical issue.

## Why the RGB label did not say black

| S4 light | Stored black reference | Measured line response | Stored white reference | Measured white response |
|---|---:|---:|---:|---:|
| Red | 510 | 925.2 | 2098 | 2302.7 |
| Green | 636 | 1052.3 | 1915 | 2175.7 |
| Blue | 564 | 916.4 | 1727 | 1926.1 |

The black-line RGB mean was **[66.0, 82.4, 76.8]**, above the configured black
cutoff of 20. Its low saturation instead produced UNKNOWN, although the BLACK
line match score still exceeded the line threshold. The stored reference
does not match this actual line/material/working height. Recalibrate using the
same black material as the line and the final mounting height, then capture white.
A wide patch of that material must cover all four detectors during Capture black;
capturing with only S4 over black would corrupt the other three references.

## Fixed-mode scoring bug corrected in source

Firmware 1.3 used the full uncalibrated ADC range for fixed-mode scores when
ambient subtraction was enabled. Different detector sensitivities therefore
made S4 exceed the black-line threshold even on white.

Prepared firmware **1.4** measures dark in fixed mode and uses the selected
color's per-detector calibration in the same response domain as RGB. It preserves
the raw ADC packet contract. Tests check fixed-mode white/black separation with
ambient enabled and disabled. RGB mode was already detecting the line.

Firmware 1.4 has **not been flashed in this diagnostic session**. The correction
still needs confirmation on the board. Recalibration is needed for correct color
labels on this line, independently of that fixed-mode correction.

## Preservation

Original mode, color and all other settings were restored after both recordings.
Calibration bytes and reference flags were verified unchanged. No flash writes
or calibration captures were performed. The serial port was closed.

Files: `s4-white.json`, `s4-s4-black.json`. Reusable collector:
`../tools/check_s4.py` (surface position must be established before running).
