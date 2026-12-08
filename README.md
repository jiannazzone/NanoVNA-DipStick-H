# Dude Tested firmware for the NanoVNA-H4

Turn a NanoVNA-H4 into an easy, handheld antenna analyzer: hold it with the
ports on top, pick a band, read the SWR. Calibration walks you through it with
an arrow pointing at the right connector.

Built on [NanoVNA-D](https://github.com/DiSlord/NanoVNA-D) by DiSlord, which is
based on the original [NanoVNA](https://github.com/ttrftech/NanoVNA) by edy555.
From DT-1.0 every screen is DipStick's own; for the full stock NanoVNA-D
screens, flash stock NanoVNA-D.

**Current version: DT-1.03** (test release). What's new in each version is in
[CHANGELOG-DT.md](CHANGELOG-DT.md).

**User manual:** [DipStick User Manual (PDF)](doc/DipStick-User-Manual.pdf),
with annotated pictures of every screen.

| Main menu | Calibrate | Antenna Check | Multi-band scan |
|---|---|---|---|
| ![Main menu](doc/dt/main-menu.png) | ![Calibrate](doc/dt/calibrate-open.png) | ![Antenna Check](doc/dt/antenna-check.png) | ![Multi-band scan](doc/dt/multi-band-scan.png) |

| SWR chart | Smith chart | Cable Check | Settings |
|---|---|---|---|
| ![SWR chart](doc/dt/chart-swr.png) | ![Smith chart](doc/dt/chart-smith.png) | ![Cable Check](doc/dt/cable-check.png) | ![Settings](doc/dt/settings.png) |

## Features

- **Portrait, ports on top**, like a handheld analyzer. Big, smooth text
  (Atkinson Hyperlegible) that's easy to read at arm's length.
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
  100 ft / 100 m, and whether the far end is open or
  shorted, with the distance to a short.
- **Multi-band scan**: best SWR and frequency in every band of a group, for
  multiband antennas, each with a 0-5 star rating.
- **Tune Mode**: one frequency, live. Big SWR with a star rating, impedance, series L or C, return
  loss, |Z|, phase and Q, and an SWR meter with a best-seen mark, for adjusting a tuner, a whip or
  a matching network. Jog or the - / + keys move the frequency, or press FREQ
  to type one in (e.g. 14.074 MHz).
- **SD card backup** (H4 hardware 4.3 and later): Settings > Back up to SD saves
  every calibration to the card's `DIPSTICK` folder; Restore from SD brings them
  back. With nothing calibrated, DipStick loads them from the card on first start.
- **Saved Results**: SAVE a reading in Antenna Check (the newest 10 are kept),
  then COMPARE draws it under a live sweep of the same band: before and after
  a trim, a storm or a new feedline.
- **Starter calibrations built in** (HF, VHF/UHF, LoRa/33cm), so a freshly
  flashed H4 measures straight away. They are approximate and say STARTER;
  calibrating a range with your own kit replaces its starter. (Before DT-1.03
  they had OPEN and SHORT swapped; see the changelog. Always do your own.)
- **Help pages**: tap a screen title with a **?** for what the screen does.
- **75 Ω reference** (Settings) for TV coax and 75 Ω antennas.
- Powers up on the **last band you used**.
- **Five themes**: DT (black and yellow), Night red, Daylight, Phosphor green,
  Colorblind-safe. Plus brightness, screen orientation, jog direction, touch
  calibration, generator chip and firmware update mode in Settings.
- Warns when nothing is connected, when the response is flat (dummy load or
  lossy coax), and when there is no calibration.
- A small easter egg for a perfect match.

## Install

Hardware: **NanoVNA-H4** (STM32F303, 4" screen). The 2.8" **NanoVNA-H**
(STM32F072) has its own build: see [On the 2.8" NanoVNA-H](#on-the-28-nanovna-h).

1. Download `NanoVNA-H4_DT-x.y.bin` from [Releases](../../releases).
2. Put the H4 in update (DFU) mode: Settings → Firmware update (press twice),
   or hold the jog button in while switching on. The screen stays dark.
3. Flash it:
   - **Windows**: STM32CubeProgrammer → USB → Connect → Erasing & Programming →
     the `.bin` file, start address `0x08000000` → Start Programming.
   - **Mac / Linux**:
     ```
     dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D NanoVNA-H4_DT-x.y.bin
     ```
   Tip: first back up what's on it now:
   `dfu-util -d 0483:df11 -a 0 -s 0x08000000:262144 -U h4-backup.bin`
4. Switch it off and on. Check Settings → Generator chip matches your H4's
   oscillator chip (most new units are MS5351); updates can reset it.

### On the 2.8" NanoVNA-H

The same screens, scaled to the H's 240 x 320 LCD. To fit the H's 128 KB of
flash and 16 KB of RAM:

- Calibration slots are kept on the SD card, as `DIPSTICK/SLOTn.CAL`. The
  last one saved is also kept in flash, so it loads without the card.
- There are no starter calibrations: calibrate once before measuring.
- There is no Firmware update item in Settings. To flash, hold the jog
  button in while switching on (the screen turns white).

The easiest way to install it is the web flasher, in Chrome or Edge:
**https://jiannazzone.github.io/NanoVNA-DipStick-H/**. It builds from `main`.

Or build it with `make DT_H=1` (gives `build/H-DT.bin`) and flash it with:
```
dfu-util -d 0483:df11 -a 0 -s 0x08000000 -D build/H-DT.bin
```
Then switch the H off and on.

### Do I need to load calibrations?

No: you can measure straight away. What you start with depends on what was
already there:

| Your H4 before installing | What DipStick does on first start | Shown as |
|---|---|---|
| Already running DipStick 0.8 or later | Keeps your calibrations | your ranges |
| Stock firmware or DipStick 0.6, with a calibration saved (most new H4s ship with one) | Imports it once | **IMPORTED** |
| An SD card with a `DIPSTICK` folder of `.CAL` files in it | Loads them, if nothing else was found | **FROM SD** |
| Any range still without one (HF, VHF/UHF, LoRa/33cm) | Uses the built-in starter for it | **STARTER** |

Bands outside those ranges (23cm) show **NO CAL** until you calibrate them:
that is normal, not a fault. Press **CAL** on the band (or Main menu →
Calibrate) and follow the arrow: OPEN, SHORT, LOAD with the kit that came with
the H4. About a minute per range, and every band in the range is then ready.

STARTER, IMPORTED and FROM SD calibrations come from another unit (or the
factory's full-range one): they work, but are rough. For the best readings, calibrate each range
you use with your own kit and cables. Then **Settings → Back up to SD** keeps a
copy on the card.

Keep your calibrations when flashing: don't tick "Full chip erase" in
STM32CubeProgrammer, and use the `dfu-util` command above as it is.

To go back to stock, flash your backup or the H4 file from
[NanoVNA-D releases](https://github.com/DiSlord/NanoVNA-D/releases).

**What's different from stock in the H4 build:** from DT-1.0 there is no
Classic Mode: the NanoVNA-D graph screens, menus and keypads are not built, and
DipStick draws everything (that freed about 30 KB for the features above).
Sweeps go up to 201 points instead of 401 (plenty for antennas), and the serial
console on the internal header pins is off. USB is unchanged, so PC programs
like NanoVNA-Saver and NanoVNA-App connect as usual and can still drive full
sweeps. For the stock screens or 401-point lab work, flash stock NanoVNA-D.

## Quick start

1. **Main menu → Calibrate → HF all bands.** Follow the arrow: OPEN, SHORT,
   LOAD on PORT 1 (top right with the ports facing up). About a minute, once.
   (You can skip this at first: the STARTER calibration gives rough readings.)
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
goes. The soft keys along the bottom and the list rows also work by touch. In
Antenna Check, tap the TARGET row to put the target back at the band center;
on a chart, tap to put the marker there. Tap a title with a **?** for help.
(Holding the jog *in* at power-on enters DFU update mode on the H4 and the H.)

## Building

```
git clone --recurse-submodules https://github.com/hamradiodude/<this-repo>.git
cd <this-repo>
make TARGET=F303          # build/H4.bin
make DT_H=1               # build/H-DT.bin, the 2.8" NanoVNA-H
```
Needs `arm-none-eabi-gcc` (tested with 13.2). The DT screens are enabled for
the F303 (H4) target only.

### Source map

| File | What it does |
|---|---|
| `vna_modules/dt_ui.c` | Portrait interface: navigation, jog/touch input, calibration wizard, multi-band scan, Cable Check, help |
| `vna_modules/dt_screens.c` | Draws each screen from a plain data model; themes |
| `vna_modules/dt_gfx.c` | Display list rendered in strips, anti-aliased text |
| `vna_modules/dt_analyzer.c` | SWR dip analysis, cable length / loss, 75 Ω reference, band presets, saved-calibration lookup |
| `vna_modules/dt_plot.c` | What the H4 build keeps of `plot.c` (DipStick draws every screen) |
| `vna_modules/dt_starter.c` | Built-in starter calibrations (generated data) |
| `vna_modules/dt_fonts.c` | Generated font bitmaps (see `tools/dtfont.py`, `vna_modules/FONTS-LICENSE.md`) |
| `tools/sim/dt_sim.c` | PC simulator: runs the real UI and analyzer code against a simulated antenna, cal parts, jog, touch and LCD |

### Testing on a PC

```
cd tools/sim
gcc -O0 -w -I../../vna_modules -o dt_sim dt_sim.c ../../vna_modules/dt_screens.c \
    ../../vna_modules/dt_gfx.c ../../vna_modules/dt_fonts.c -lm
mkdir -p out && ./dt_sim
```
It walks every screen and path (calibration with wrong parts, bands, multi-band
scan, charts, a simulated coax for Cable Check, settings, help) and saves
screenshots to `out/`.

## Credits and licenses

- Firmware: GPL v3 or later, same as NanoVNA-D. See the source headers.
- NanoVNA-D by DiSlord; original NanoVNA by edy555 (ttrftech).
- Power-on band and CB / 23cm presets: ideas from
  [NanoAnalyzer](https://github.com/pcpackrat/NanoAnalyzer) by pcpackrat.
- Testing and issue reports: **qetuo** (band arrows into uncalibrated bands,
  button outlines on the dark themes, SWR at target as the main reading,
  23cm calibration check).
- Text: Atkinson Hyperlegible by the Braille Institute (SIL Open Font
  License 1.1), converted to bitmaps; Ohm sign from DejaVu Sans. See
  `vna_modules/FONTS-LICENSE.md`.
- Original NanoVNA-D README: [doc/README-NanoVNA-D.md](doc/README-NanoVNA-D.md).

Not affiliated with RigExpert or any analyzer maker. Use at your own risk;
the NanoVNA puts out a very low-power signal and is not for transmitter power.

**Dude Tested** · 73
