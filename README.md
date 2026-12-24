# Picklez

![Picklez](docs/screenshots/picklez.png)

The green mid-hump overdrive for Akai MPC standalone, by GreasyCratez. Modelled on the classic circuit: the
clipping stage with the clean signal riding through it, the 720 Hz corner, the active tone stage and the output.
Five voices on one switch. Stereo effect.

**Status: 0.1.0, tested on an MPC Key 61 (MPC OS 3.11.0.12).**

## Needs

MPC OS 3.10.1 or later, with External plugins enabled (Preferences → Enhancements (Beta) → Enable Enhancements and
External Plugin Support). Copy the folder `GreasyCratez - VST - Picklez` into a `VST2 Plugins` folder on a drive.

On an **MPC Sample** it runs as Knob FX (firmware 1.4.0 or later; MIDI Config → Dev Enhancements (Beta), then Custom
Plug-In Support), installed through the microSD card in SD Card Access mode (SDK `docs/knob-fx.md`).

| MPC Sample | Parameter | What it does | At Init |
|---|---|---|---|
| Knob 1 | Drive | how hard the clipping stage is pushed (Overdrive on the pedal) | 12:00 (noon) |
| Knob 2 | Tone | dark to bright | 12:00 (noon) |
| Knob 3 | Level | how loud it comes out | 12:00 (noon) |
| SHIFT knob 1 | Voice | '79, '82, Asym, LED, Lift | '79 |
| SHIFT knob 2 | Bass | how much low end is driven | Stock |
| SHIFT knob 3 | Blend | clean to all pedal | Pedal |

It loads as **Init**: '79 voice, the three pedal knobs at noon, engaged, about as loud as bypass. You hear the drive at
once on anything with some level. The settings not on a knob stay at Init's: Mids and Bite stock, Gate, Tight and Boost off.

## The page

Two pages: **PEDAL** and **BENT**. PEDAL has the pedal on the left (Overdrive, Tone, Level, square footswitch, red light)
and our control deck on the right. 22 parameters.

On the Key 61 and other MPCs, the PEDAL page's Q-Link columns:

| Q-Link column | Controls |
|---|---|
| Play | Overdrive, Tone, Level, Voice |
| Shape | Bass, Mids, Blend, Gate |
| More | Bite, Tight, Boost, Boost Amt |
| Out | Engage, Trim |

* **Overdrive**: about 21 to 41 dB of gain above 720 Hz in the circuit. Lows stay cleaner, so chords keep their shape.
* **Voice** `'79` (stock), `'82` (brighter output), `Asym` (three diodes, even harmonics), `LED` (more headroom),
  `Lift` (no diodes, only the op-amp's limit). The voices are level-matched. The screen draws the hump and each voice's
  clipping shape (at low levels all five share the same tone curve, apart from '82).
* **Bass**: moves the 720 Hz corner, tight to full. **Mids**: the hump flatter or taller. Centre = stock.
* **Blend**: from clean to all pedal. Turn it down on drums, bass and keys to keep their punch.
* **Bite**: the feedback capacitor and top end, soft to open. **Tight**: high-pass before the drive.
* **Gate**: quietens noise between hits. **Boost**: up to +20 dB after the pedal, for slamming an amp such as Ampz.
  It has a safety ceiling: at high settings the output flattens near full scale instead of going over.
* **BENT** page: Howl, Starve, Finger, Cold Joint, Ripple, Leak, Diodes (Stock / Ge / OneLeg), Bend. With Bend off the
  sound is exactly the normal pedal's.

## Programs

Init, Amp Slammer, Bottle Blues, Singing Lead, Night Club Keys, Drum Room Heat, Snare Crack, Sample Warmer,
Tight Chug, Open Wide, Bass Grit, Honk Lo-Fi, and four bent ones: Sour Brine, Cracked Jar, Vinegar Howl, Lid Off.

## Level

At Init the pedal is about as loud as bypass (pluck -1.4 dB, chord +0.8 dB). The family's wet-level test has no
failures; these programs may come out up to about 2 dB over the input on a sustained chord or at Blend full, because an
overdrive evens out levels and holds notes up: Amp Slammer, Bottle Blues, Singing Lead, Night Club Keys, Drum Room Heat,
Open Wide, Bass Grit, Honk Lo-Fi, Bent: Sour Brine, Bent: Lid Off. Quiet material is lifted by the drive, as on the
pedal. Turn Level up (or switch Boost on) when you want to push what follows.

## CPU and memory

About 2.1 % of one core of a desktop PC, stereo, worst program. Not measured on an MPC; expect several times that there.
Tables are built once at load (about 1.1 MB, about 30 ms on the PC).

## Not there / honest limits

* A model, not a clone: several values and the tapers are our reading ; no real unit was measured.
* The real '82 differs from the '79 only in two output resistors, which hardly change anything on paper. Our `'82` voice
  adds a small top-end lift so there is something to hear. A fuller **Bass** setting is turned down a little so it is not also louder.
* 4x oversampled with anti-aliased clipping. With Overdrive full on a hot 5 kHz sine the strongest alias is at least 62 dB down (44.1 and 48 kHz).
* Latency is reported as 0; the resampling filters add a few samples.

## Build

    python tools/build_all.py

## Changes

* **0.1.0** (2026-12-23): first version.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez).

## Licence

Licence: MIT (`LICENSE`). Font: Barlow (OFL, `tools/fonts/`). The PICKLEZ lettering and the pickle are our own drawings.
