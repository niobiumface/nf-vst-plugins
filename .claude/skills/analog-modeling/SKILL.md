---
name: analog-modeling
description: Literature map and method for modelling analog audio hardware - vacuum tubes, transformers and hysteresis, wave digital filters, antiderivative antialiasing, calibration against measurements. Use when improving the realism of a Studio Series model or starting a new hardware-style unit.
---

# Analog modelling

## Method
1. Find facts in this order: manufacturer data > schematic > measurements of a real unit > forum posts. Label which is
   which in comments. Do not present an estimate as a spec.
2. Model what is audible first: gain law, detector, then nonlinearity, then frequency response, then noise.
3. Calibrate against numbers, and keep the measurement in the snapshot tool so it can never silently regress.
4. If no real unit is available, say "inspired by", not "matches". VMC-1 has **not** been measured against hardware.

## What is known about the classic 436-style vari-mu (forum analysis, GroupDIY, not manufacturer data)
- Push-pull 6BC8 gain stage: the balance of the halves decides low-frequency thump.
- Sidechain tapped from the line amp output; the 6AL5 conducts when peaks exceed a DC bias set by the threshold.
  The rectified negative voltage biases the grids (roughly 0 to -10 V reported; up to about -30 V on heavy designs).
- Threshold feels soft at low bias and sharper at high bias, because the grid law is curved.
- Attack around 50 ms is commonly quoted; recovery about 0.3-1.3 s on the 436C. VMC-1 deliberately offers a wider range.

## Upgrade paths, by expected audible gain
| upgrade | literature | cost |
|---|---|---|
| Measured 6BC8 gain law (table of gm vs bias) instead of the ideal exponential | tube data sheet curves | low |
| Transformer hysteresis (Jiles-Atherton) instead of the static low-band curve | Holters & Zoelzer, DAFx 2016; De Paiva et al., WDF transformer, EURASIP JASP 2011 | medium |
| Triode as a solved circuit stage (WDF) | D'Angelo, Pakarinen, Valimaki, IEEE TASLP 2013; RT-WDF (DAFx 2016) | high |
| Antiderivative antialiasing to lower the oversampling need | Parker et al., DAFx 2016; Bilbao et al. | medium |

## Rules
- A new model must beat the old one in a listening test, not only on paper.
- Every upgrade keeps the `--audit` and `--measure` gates and the CPU budget of `studio-dsp`.
