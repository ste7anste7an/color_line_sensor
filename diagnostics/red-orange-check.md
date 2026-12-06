# Red / light-orange USB comparison — 2026-11-29

The first sample was initially described as yellow, then the user clarified
that it looks like **light orange**. It is treated as Orange (label 9), not as
a true-yellow calibration reference. Red was recorded separately.

Firmware measured: 1.5. Both recordings preserved and restored configuration
and all reference calibration. No flash writes were performed.

| Detector | Light-orange calibrated RGB mean | Red calibrated RGB mean |
|---|---|---|
| S1 | [146.9, 22.2, 0] | [159.3, 0, 0] |
| S2 | [177.0, 20, 0] | [194.0, 0, 0] |
| S3 | [145, 13.9, 0] | [155.0, 0, 0] |
| S4 | [148, 14.3, 0] | [155, 0, 0] |

Light orange has green at approximately 10–15% of red, while red has
essentially zero green. The old generic classifier required a second channel
at 65% of the largest, so both surfaces were called red. Orange also lacked a
dedicated label. These measurements show a repeatable signal difference that
per-detector material references can use.

Firmware 1.6 adds Orange as label/target 9 and taught material references.
Regression tests replay every distinct calibrated RGB vector from these
recordings: all light-orange samples resolve to Orange and all red samples
remain Red when their measured references are active. Ideal green, blue and
yellow vectors remain in their own classes in those tests.

No true-yellow or additional orange material was available, so recognition
of those actual materials was not hardware-verified. The new firmware and
references have not been loaded onto the sensor in this session.

## Files

- `s4-yellow.json`: initial light-orange measurement (historical filename retained).
- `s4-red.json`: red measurement.
- `color-sample-references.json`: normalized per-detector Red/Orange models and
  the exact RGB calibration required for importing them.
- `../tests/color_sample_fixture.h`: reduced distinct-vector regression fixture.

After flashing 1.6, use the dashboard to teach Orange and Red and save to flash.
Alternatively, `library/load_color_samples.py` can import the recorded models
if the active RGB calibration matches exactly. The helper refuses a mismatch
or overlapping profiles, and saves to flash only with `--save`.
