# DipStick for the 2.8" NanoVNA-H

Turn a 2.8" NanoVNA-H into an easy, handheld antenna analyzer: hold it with the
ports on top, pick a band, read the SWR. Calibration walks you through it with
an arrow pointing at the right connector.

This is a port of [DipStick](https://github.com/HamRadioDude/NanoVNA-DipStick)
by HamRadioDude (Dude Tested), written for the 4" NanoVNA-H4, to the 2.8"
NanoVNA-H (STM32F072, 240 x 320 screen). It's a separate project now: it builds
for the H only, and changes from DipStick are brought over by hand. DipStick is
built on [NanoVNA-D](https://github.com/DiSlord/NanoVNA-D) by DiSlord, which is
based on the original [NanoVNA](https://github.com/ttrftech/NanoVNA) by edy555.

**Install:** the [web flasher](https://jiannazzone.github.io/NanoVNA-DipStick-H/)
(Chrome or Edge, nothing to install). It always has the latest build of `main`.

Based on DipStick **DT-1.03**. DipStick's own history is in
[CHANGELOG-DT.md](CHANGELOG-DT.md), with the H port's changes at the top.

| Main menu | Calibrate | Antenna Check | Multi-band scan |
|---|---|---|---|
| ![Main menu](doc/dt/main-menu.png) | ![Calibrate](doc/dt/calibrate-open.png) | ![Antenna Check](doc/dt/antenna-check.png) | ![Multi-band scan](doc/dt/multi-band-scan.png) |

| SWR chart | Smith chart | Cable Check | Settings |
|---|---|---|---|
| ![SWR chart](doc/dt/chart-swr.png) | ![Smith chart](doc/dt/chart-smith.png) | ![Cable Check](doc/dt/cable-check.png) | ![Settings](doc/dt/settings.png) |

## Features

- **Portrait, ports on top**, like a handheld analyzer. Smooth, anti-aliased
  text (Atkinson Hyperlegible) sized for the 2.8" screen, and tall list rows
  and keys that are easy to hit with a finger. Long lists scroll.
- **Calibration wizard**: an arrow points at PORT 1, then OPEN, SHORT, LOAD.
  If you attach the wrong part it tells you ("That reads like an OPEN").
  Calibrations are saved by range: HF all bands, VHF/UHF, LoRa/33cm, or one band.
- **Antenna Check**: large SWR at your target frequency with a star rating,
  the best SWR and where it is (flagged when the dip is past the sweep edge),
  impedance at the target, 2:1 bandwidth, SWR at both band edges, and a
  **lengthen / shorten** hint.
- **Band presets**: 160m to 23cm, LoRa 433/868/915, Airband, MURS, Marine,
  GMRS/FRS and CB. Each shows which saved calibration covers it.
- **Band ▲ / ▼**: the arrow keys either side of BAND in Antenna Check step to
  the next band (30m → 20m, 10m → 6m), no menus.
- **Charts**: SWR, Smith (with the 2:1 circle) and R + jX across the band, with
  a marker you move with the jog or a tap: frequency, SWR, impedance and
  return loss at the marker.
- **Cable Check**: coax length (feet or metres, from the coax type's velocity
  factor), loss on the band you're using, a loss table for every band from
  160m to 70cm plus LoRa 868 and 915 (with a LoRa calibration), also per
  100 ft / 100 m, and whether the far end is open or shorted, with the
  distance to a short.
- **Multi-band scan**: best SWR and frequency in every band of a group, for
  multiband antennas, each with a 0-5 star rating.
- **Tune Mode**: one frequency, live. Big SWR with a star rating, impedance,
  series L or C, return loss, |Z|, phase and Q, and an SWR meter with a
  best-seen mark, for adjusting a tuner, a whip or a matching network. Jog or
  the - / + keys move the frequency, or press FREQ to type one in.
- **Calibrations on the SD card**: each of the 7 slots is a file in the card's
  `DIPSTICK` folder. Settings → Back up to SD / Restore from SD copy them all.
- **Saved Results**: SAVE a reading in Antenna Check (the newest 10 are kept),
  then COMPARE draws it under a live sweep of the same band: before and after
  a trim, a storm or a new feedline.
- **Help pages**: tap a screen title with a **?** for what the screen does.
- **75 Ω reference** (Settings) for TV coax and 75 Ω antennas.
- Powers up on the **last band you used**.
- **Five themes**: DT (black and yellow), Night red, Daylight, Phosphor green,
  Colorblind-safe. Plus screen orientation, jog direction, touch calibration
  and generator chip in Settings.
- Warns when nothing is connected, when the response is flat (dummy load or
  lossy coax), and when there is no calibration.
- A small easter egg for a perfect match.

## Install

You need a 2.8" NanoVNA-H (STM32F072). An SD card in it is strongly
recommended: that is where calibrations are kept.

**Web flasher (easiest):** open
**https://jiannazzone.github.io/NanoVNA-DipStick-H/** in Chrome or Edge on a
computer and follow the steps.

**By hand:**

1. Put the H in update (DFU) mode: switch it off, hold the jog switch *in*,
   switch it on, then let go. The screen turns white.
2. Flash a build with [dfu-util](https://dfu-util.sourceforge.net/): your own
   `build/DipStick-H.bin` (see Building), or the web flasher's
   [firmware file](https://jiannazzone.github.io/NanoVNA-DipStick-H/firmware/NanoVNA-H_DipStick.bin):
   ```
   dfu-util -d 0483:df11 -a 0 -s 0x08000000 -D DipStick-H.bin
   ```
   Tip: first back up what's on it now:
   `dfu-util -d 0483:df11 -a 0 -s 0x08000000:131072 -U h-backup.bin`
3. Switch it off and on. Run Settings → Touch calibration, and check Settings →
   Generator chip matches your H's oscillator chip (most new units are
   MS5351).

There is no Firmware update item in Settings: entering DFU from the firmware
hangs the H. Use the jog switch at power-on.

### Calibrations

There are no built-in calibrations: **calibrate once before measuring**.
Main menu → Calibrate → HF all bands, then OPEN, SHORT and LOAD with the kit
that came with the H. About a minute per range, and every band in the range is
then ready. Bands outside your calibrated ranges show **NO CAL** until you
calibrate them.

Where they are kept: each slot is `DIPSTICK/SLOTn.CAL` on the SD card, and the
H's flash keeps an index of them plus a copy of the last one saved. So:

- With a card, all 7 slots work.
- Without a card, only the last calibration you saved is there.
- If the H has no calibration at all at power-on (after a full erase, say), it
  loads the card's `DIPSTICK` files, shown as **FROM SD**.

A full flash (the web flasher's default, or a full chip erase) clears the
H's settings and calibration index; the files on the card are untouched.
**Settings → Back up to SD** before flashing keeps a fresh copy.

To go back to stock, flash your backup or the H file from
[NanoVNA-D releases](https://github.com/DiSlord/NanoVNA-D/releases).

**What's different from stock NanoVNA-D:** DipStick draws every screen: the
NanoVNA-D graph screens, menus and keypads aren't built. Sweeps go up to 101
points, and the serial console on the internal header pins is off. USB is
unchanged, so PC programs like NanoVNA-Saver and NanoVNA-App connect as usual.

## Quick start

1. **Main menu → Calibrate → HF all bands.** Follow the arrow: OPEN, SHORT,
   LOAD on PORT 1 (top right with the ports facing up). About a minute, once.
2. **Antenna Check → BAND → HF → 20m.** Read the big number. The ▲ / ▼ keys
   either side of BAND step to the next band.
3. Turn the jog to move the target frequency, follow the SHORTEN / LENGTHEN
   hint, sweep again.

Calibrate at the point where your antenna connects (the end of your cable or
adapter). Redo it when you change cables or adapters.

## Controls

| | Jog up / down | Jog press | Jog long press |
|---|---|---|---|
| Lists | move selection | open | back |
| Antenna Check | move target frequency | main menu | main menu |
| Tune Mode | move frequency | next step size | main menu |
| Frequency pad | | enter as MHz | back to Tune Mode |
| Charts | move marker | next chart | main menu |
| Cable Check | coax type | measure | main menu |
| Help pages | | back | back |

Hold the jog up or down to keep moving; the longer you hold, the faster it
goes. The soft keys along the bottom and the list rows also work by touch;
lists scroll to keep the selection on screen. In Antenna Check, tap the TARGET
row to put the target back at the band center; on a chart, tap to put the
marker there. Tap a title with a **?** for help. Holding the jog *in* at
power-on enters DFU update mode.

## Building

```
git clone https://github.com/jiannazzone/NanoVNA-DipStick-H.git
cd NanoVNA-DipStick-H
make                      # build/DipStick-H.bin
make flash                # with the H in DFU mode
```
Needs `arm-none-eabi-gcc` (the web flasher's build uses ARM GNU Toolchain
15.2.rel1). Flash is tight: about 1.4 KB of the 116 KB for code is free.

### Source map

| File | What it does |
|---|---|
| `vna_modules/dt_ui.c` | Portrait interface: navigation, jog/touch input, calibration wizard, multi-band scan, Cable Check, help |
| `vna_modules/dt_screens.c` | Draws each screen from a plain data model; themes |
| `vna_modules/dt_gfx.c` | Display list drawn in strips, anti-aliased text; scales the 320 x 480 layout to the 240 x 320 LCD |
| `vna_modules/dt_analyzer.c` | SWR dip analysis, cable length / loss, 75 Ω reference, band presets, saved-calibration lookup |
| `vna_modules/dt_cal_sd.c` | Calibration slots on the SD card, with an index and the last one saved in flash |
| `vna_modules/dt_plot.c` | What's left of NanoVNA-D's `plot.c` (DipStick draws every screen) |
| `vna_modules/dt_fonts.c` | Generated font bitmaps (see `tools/dtfont.py`, `vna_modules/FONTS-LICENSE.md`) |
| `flasher/` | The web flasher (WebUSB, STM32 DfuSe); `.github/workflows/flasher.yml` builds and publishes it |
| `tools/sim/dt_sim.c` | PC simulator: runs the real UI and analyzer code against a simulated antenna, cal parts, jog, touch and LCD |

### Testing on a PC

```
cd tools/sim
gcc -O0 -w -DDT_GFX_PEAKS -I../../vna_modules -o dt_sim dt_sim.c \
    ../../vna_modules/dt_screens.c ../../vna_modules/dt_gfx.c ../../vna_modules/dt_fonts.c -lm
mkdir -p out && ./dt_sim
```
It walks every screen and path (calibration with wrong parts, bands, multi-band
scan, charts, a simulated coax for Cable Check, settings, help), fails on any
text drawn over other text, and saves 240 x 320 screenshots to `out/`.

The SD calibration store has its own test:
```
cc -std=c11 -Wall -Wextra -I. -o /tmp/cal_sd_test tools/sim/cal_sd_test.c && /tmp/cal_sd_test
```
The web flasher's protocol code: `node flasher/test/dfuse.test.mjs`.

## Credits and licenses

- Firmware: GPL v3 or later, same as NanoVNA-D. See the source headers.
- DipStick by HamRadioDude ([Dude Tested](https://github.com/HamRadioDude/NanoVNA-DipStick));
  NanoVNA-D by DiSlord; original NanoVNA by edy555 (ttrftech).
- Power-on band and CB / 23cm presets: ideas from
  [NanoAnalyzer](https://github.com/pcpackrat/NanoAnalyzer) by pcpackrat.
- DipStick testing and issue reports: **qetuo**.
- Text: Atkinson Hyperlegible by the Braille Institute (SIL Open Font
  License 1.1), converted to bitmaps; Ohm sign from DejaVu Sans. See
  `vna_modules/FONTS-LICENSE.md`.
- DipStick's user manual, written for the H4 (the screens are the same, laid
  out for the bigger LCD): [doc/DipStick-User-Manual.pdf](doc/DipStick-User-Manual.pdf).
- Original NanoVNA-D README: [doc/README-NanoVNA-D.md](doc/README-NanoVNA-D.md).

Not affiliated with RigExpert or any analyzer maker. Use at your own risk;
the NanoVNA puts out a very low-power signal and is not for transmitter power.
