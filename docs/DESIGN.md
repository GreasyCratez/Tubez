# Tubez: design notes

## What it is modelled on

A passive tube program equalizer of the 1950s and its mid-range companion: the passive networks from their published part values, the
order of the controls and the general look (blue-grey panel, white print, black fluted knobs, bar pointers, toggle and jewel). No
name, logo, font or artwork of any maker is used; neither appears in the plugin. No unit was measured, no capture or impulse response used.

**Sources**: published operating manuals, product pages, schematics of both networks, notes on the coil, magazine reviews (shapes of
boost + cut) and a published wave-digital-filter study (facts only, no code).

## The networks

`src/tz_net.h`: both networks as state equations with the real capacitor voltages and coil currents as states, trapezoidal, passive, so
they stay stable while anything moves. Coils and capacitors are pre-warped to the frequency on the label.

| | Tubez | published |
|---|---|---|
| Low Boost 10 at 60 Hz | +14.1 dB | 13.5 |
| Low Cut 10 at 60 Hz | -17.2 dB | 17.5 |
| High Boost 10, sharp | +19.0 dB | 18 |
| High Boost, sharp minus broad | 8.2 dB | 9 (review) |
| High Cut 10 at 5 / 10 / 20 kHz | -15.8 / -14.0 / -14.0 dB | 16 |
| Low Boost 2.5 + Low Cut 2.5 at 60 Hz | +2.7 dB, dip -1.1 dB at 1.4 kHz | about +3 / -2 (review) |
| Low Peak / Dip / High Peak at 10 | +10.3 / -11.5 / +8.5 dB | 10 / 10 / 8 |

**Our reading, no source**: log pots reach 20 % at half travel; the High Cut capacitors add up (47 / 94 / 244 nF); coils have 30 ohm plus
100 ohm per henry; which dip coil goes with which capacitor (all land within 4 % of the label); the music spectrum behind Match.

Processed sound against the analogue formula, 44.1 / 48 / 96 kHz (`tests/dsp_test.cpp`, group curves): median 0.15 dB, 95 % of the
points under 0.36 dB, worst 0.49 dB at 20 kHz, under 10 kHz never more than 0.39 dB (sharpest bells).

## The sound

    in > 2x > mid network > 2x > program network > down > MATCH, WORKS ON > bends > DRIVE (iron, tube) > MIX > down > OUTPUT

- The program network runs at 176 / 192 kHz. A 2x network, also a fitted one, was up to 3 dB off at 20 kHz.
- The tube is an off-centre x / sqrt(1 + x^2) in double precision (in float its rounding was a -125 dB floor, which showed in the curves
  below 40 Hz). Distortion with Drive 0 follows the published 0.15 % at +10 dBm, taken as -12 dBFS.
- The output stage is straight to 0.6, bends over to 0.86; ringing of the filters on hard edges is held under full scale (or under the
  input, where that is hotter).
- Works On: the untouched half goes through the same half-band filters, so both halves stay in phase.
- Match: a fixed gain per setting from the response and a music-shaped spectrum. It only takes 60 % (as an exponent) of a needed lift, so a
  heavy cut is not blown up. Output comes after it: with Match on, Output moves the level by exactly its dB (error under 0.03), and Drive leaves
  the match gain untouched while the sound differs by -18 dB (Drive 3) and -11 dB (Drive 10) from Drive 0.
- Mix 0 is the untouched input, bit for bit. Bend off is bit-identical to the plugin without the bends, in every mode.

## Screen

`tools/panel_geom.py` (positions) > `tools/panel_paint.py` (print and parts list) > `tools/dyn_plates.py` (Blender Cycles) >
`tools/make_skin.py` (TUI, Q-Links, previews). `make_skin.py` stops if the bake is older than the scene.

- **The knobs really turn**: 101 rendered pictures per knob size, one per position for the bar pointers, over a shadow catcher, so flutes,
  line and shadow are right in every position. The shadow is faded to nothing before its square ends.
- **The curve**: one slider per 3 px column (136, 240 rows for +-20 dB): its revealed picture is the blue under the line, its thumb a soft
  3 px piece of the ivory line whose glow narrows the gaps where the curve is steep. On the sharpest High Boost the flanks still look
  dotted: closing them needs a second value per column, twice the announcements. 29 spectrum bars and the grid lie on top; the dB scale has
  its own margin in the glass.
- A clear button over the glass (on the unused display parameter Glass 1) takes the taps, so nobody drags a column.
- Dots, not lines, at the numbers: a line beside a number reads as a minus.
- Displays are parameters 28 to 193. The screen thread announces at most 20 a tick (30 ms) for the curve: 745 to 900 a second measured
  while a knob turns without a stop, about 125 playing, none in silence.
- 33.2 MB unpacked. The Caps keys get 56 px high clear buttons over the shared board's 40 px pictures. BENT: wedgwood mask, a walrus in a swim ring, `REV GC-131`.
