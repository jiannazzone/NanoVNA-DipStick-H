# Changelog

## DipStick-H (the 2.8" NanoVNA-H port, based on DT-1.03)
- Builds for the 2.8" NanoVNA-H (STM32F072) only. The H4 build, the stock
  NanoVNA-D build and NanoVNA-D's classic menus are gone from the source.
- Screens laid out as on the H4 and drawn at 240 x 320, with fonts cut for the
  smaller LCD; small and body text near full size for legibility.
- Lists have two-line rows (the item, its value below), about 45 px tall, and
  scroll; soft keys 32 px tall.
- Calibration slots live on the SD card (`DIPSTICK/SLOTn.CAL`), with an index
  and the last calibration saved in flash: the H has no room for seven.
- No built-in starter calibrations (they were measured on an H4, and don't
  fit): calibrate once first, or let the card's files load as FROM SD.
- Settings: no Firmware update item (entering DFU from the firmware hangs the
  H; hold the jog at power-on) and no Brightness (the H's backlight is fixed).
- Screen orientation: the H's LCD is mounted the other way round, so "Ports on
  top" uses the other portrait; touch and jog are unchanged.
- Fixed: on the SWR chart, a "2" was drawn under the "2:1" label, and the band
  label could land on the scale's top value.
- Web flasher on GitHub Pages, built from `main`.

The rest of this file is DipStick's own history, written for the H4.


## DT-1.03
- Fixed: the built-in STARTER calibrations (HF, VHF/UHF and LoRa / 33cm) had
  OPEN and SHORT swapped. I mixed up the OPEN and SHORT plugs when I made
  them. SWR was right, but Cable Check called every open cable a SHORT, and
  the Smith chart and R + jX showed impedances mirrored. The starters are
  corrected, and an old swapped starter already on your H4 is replaced at
  power-on. Calibrations you made yourself are never touched.
- The starters are better now, but they come from another H4: always
  calibrate each range with your own kit. If every cable reads SHORT in
  Cable Check, check your own calibration plugs the same way: an empty
  PORT 1 is always a true OPEN.

## DT-1.02
- Settings → About: two QR codes, Buy Me a Coffee and the Dude Tested YouTube
  channel, drawn dark on white so phones scan them on any theme.
- Cable Check: loss at LoRa 868 and 915 MHz too, measured with your LoRa / 33cm
  calibration when you have one. The loss table now has 12 bands, and long
  lists tighten their rows to fit the screen.

## DT-1.01
- Cable Check: loss on the band you're using ("LOSS ON 20m"), plus the other
  side of 28 / 146 MHz.
- Cable Check: new TABLE key with the loss on every band, 160m to 70cm, one
  way through the cable and per 100 ft (or 100 m) from the measured length.
  Bands losing more than 3 dB (half the power) show in orange.
- Cable Check keys: COAX, FT / M, TABLE, MENU, MEASURE.
- Hold the jog up or down to keep moving: after 0.4 s it repeats (target
  frequency, Tune frequency, chart marker, lists), and speeds up after 2 s
  and 4 s. Let go to stop.
- Fixed: touch and the jog worked upside down (screen fine) on H4s where
  the stock firmware's FLIP DISPLAY had been turned on. DipStick now clears
  that setting at power-on. If you mirrored your touch calibration to work
  around it, run Settings → Touch calibration again normally. Thanks to
  k2ece and ensjens for reporting it (issue #5).

## DT-1.0
- **Classic Mode removed** from the H4 build: DipStick draws every screen.
  That freed about 30 KB of flash for everything below. For the stock
  NanoVNA-D screens, flash stock NanoVNA-D. USB / PC programs unchanged.
- **Charts**: DipStick's own portrait SWR, Smith (2:1 circle) and R + jX
  charts with a marker (jog or tap): frequency, SWR, impedance, return loss.
  Jog push or CHART switches chart; the arrows step bands.
- **Cable Check**: coax length in feet or metres from the coax type's velocity
  factor (RG-58, RG-8X, RG-213, LMR-240, LMR-400, RG-174, RG-316, RG-6,
  RG-59), loss at 28 and 146 MHz, open or shorted far end with the distance to
  a short, and a warning when an antenna is still connected.
- **Starter calibrations built in** for HF, VHF/UHF and LoRa/33cm, used for
  any of those ranges with nothing else: a freshly flashed H4 measures
  straight away. Shown as STARTER (status bar in orange); calibrating a range
  replaces it. Calibrate still says START HERE until you do.
- **Help pages**: tap a title with a ? for what that screen does.
- **75 Ω reference** in Settings: SWR and the Smith chart against 75 Ω.
- **Tune Mode**: new |Z|, phase and Q row.
- **Settings**: Generator chip (Si5351 / MS5351 / SWC5351, was only in Classic)
  and Firmware update (DFU, press twice).

## DT-0.94
- Calibration on 23cm (and other high ranges): the OPEN step no longer says
  "reads like a LOAD" when the part is right. Above 300 MHz the H4's raw
  signal is much weaker, so the OPEN is now only judged on its own up to
  300 MHz. Above that, the SHORT step compares the two, and if the OPEN was
  really a LOAD it says "OPEN read like a LOAD" with a REDO OPEN key.
- Reported by qetuo, thanks!

## DT-0.93
- Antenna Check's big number is now the SWR at your TARGET frequency (where
  you'll operate), with GOOD / OK / HIGH and the stars rating it. Before, it
  was the lowest SWR in the sweep, which is misleading when that lowest point
  is just the edge of the sweep.
- New BEST SWR row: the lowest SWR and its frequency, e.g. "1.20 at 14.050
  MHz", or "1.24 at low edge" in orange when the real dip is outside the sweep
- The impedance row is now at the target too (Z AT TARGET)
- SHORTEN / LENGTHEN hint unchanged
- Reported by qetuo, thanks!

## DT-0.92
- Band ▲ / ▼ now also open bands with no calibration (e.g. LoRa 433 to
  LoRa 868). They show NO CAL, NOT CALIBRATED and a CAL key instead of being
  skipped, so it doesn't look like the key did nothing.
- Soft keys are drawn as buttons (filled, outlined, with gaps) in every
  theme. Before, only the last key stood out and the others looked like
  plain text on the dark themes.
- No star rating when there is no calibration (readings are rough)
- Both issues reported by qetuo, thanks!

## DT-0.91
- Type a frequency in Tune Mode: FREQ (or tap the frequency) opens a number
  pad. Type e.g. 14.074 and press MHz, or 7150 and press kHz. Jog push is
  MHz, BACK leaves it unchanged. 10 kHz up to the H4's top end.
- Star rating (0-5) in Tune Mode too, under GOOD / OK / HIGH
- H4 build leaves out Classic Mode's SD file browser, TIFF screenshots and
  firmware dump to make room. DipStick's SD backup and restore are unchanged.

## DT-0.9
- Band up / down on Antenna Check: the two arrow keys either side of BAND
  step to the next calibrated band (30m to 20m, 10m to 6m). Amateur bands
  are one chain; LoRa and the other services step among themselves. Bands
  with no calibration are skipped. The band is remembered for power-up once
  it has stayed for 5 seconds (one flash write, not one per press).
- Tap the TARGET row to put the target back at band center (was a key)
- Debug build: the "alive" log line is every 30 s instead of 3 s

## DT-0.8
- SD card (H4 hardware 4.3 and later): Settings > Back up to SD writes every
  calibration slot to DIPSTICK/SLOTn.CAL; Restore from SD (press twice)
  puts them back. On a first start with nothing calibrated, DipStick loads
  any DIPSTICK/*.CAL from the card and shows them as FROM SD.
- Calibration spike repair: readings taken right after the generator
  changes mode (300 MHz on the H4) could leave a few nonsense points;
  they are now replaced from their neighbours after every calibration
- H4 build leaves out backup-register restore, data smoothing, grid values
  and resonance search (Classic-only) to make room
- Jog wheel direction fixed for the ports-on-top screen (rolling up moves
  up); the flipped screen swaps it back, and Settings > Jog still reverses it
- Fixed: 201-point builds never drew DipStick (the Classic Smith chart
  stayed up). Its drawing memory was borrowed from the classic plot's
  trace index, which shrinks with the point count to about 4 KB; DipStick
  now has its own 8 KB.
- Fixed: a freeze at power-on after moving from a 401-point build. Marker
  positions and the point count restored from flash or the backup
  registers could point past the end of the 201-point arrays; both are
  now clamped. The calibration import is marked done before it runs.
- Imports calibrations kept in the stock layout once, on the first start:
  a seller's factory calibration, or one made in DipStick 0.6. They are
  resampled to 201 points, saved to free slots and shown as IMPORTED.
  Your own calibrations of the same range take priority.
- Stars are larger (their own 16 and 24 px fonts) and always yellow
- Star rating (0-5) for the dip SWR in Antenna Check, Multi-band Scan and
  Saved Results: 5 at 1.20 or lower, 4 to 1.50, 3 to 2.00, 2 to 2.50,
  1 to 3.00
- Fixed: 0.7 could stop at power-on on the Classic Smith chart. Drawing
  Antenna Check ran out of stack on the UI thread; the curve points now
  live off the stack and the thread has 1.5 KB instead of 1 KB
- Always starts in DipStick at power-on, even if Classic Mode was in use
  (hold the jog up or down at power-on for Classic)
- Tune Mode: one frequency, live. SWR, impedance, series L or C, return
  loss and an SWR meter with a best-seen mark. Jog or - / + moves the
  frequency; STEP (or a jog press) cycles 100 Hz to 1 MHz.
- Sweeps are 201 points (was 401): faster, about 11 KB more free RAM,
  and calibrations take half the flash, so all 7 slots are back
  (HF, VHF/UHF, LoRa/33cm and 4 single-band). Recalibrate after updating.
- Saved results now live in a fixed flash page next to the settings, so
  later calibration changes never move them. Results saved in 0.7 are
  not carried over.

## DT-0.7
- Saved Results: SAVE in Antenna Check keeps the result (newest 10).
  COMPARE draws a saved curve under a live sweep of the same band, with
  "was 1.20 · 14.050" under the verdict. DELETE asks before deleting.
- Antenna Check keys are now BAND, TARGET, SAVE, MENU (theme stays in
  Settings). While comparing, TARGET becomes CLEAR.
- Fixed: ON TARGET could show leftover numbers after it
- H4 flash layout: 5 calibration slots instead of 7 (HF, VHF/UHF,
  LoRa/33cm and 2 single-band), freeing 32 KB for new features.
  Recalibrate once after updating.

## DT-0.6
- Powers up on the last band used (if a calibration still covers it)
- New presets: 23cm, CB (26.965–27.405 MHz)

## DT-0.5
- Multi-band scan (best SWR and dip frequency per band, per group)
- First run lands on Calibrate (START HERE)
- Not-calibrated warning on Antenna Check with a CAL key
- Settings: brightness, touch calibration
- Never stuck in classic screens: long-press the jog, or ◀ DT MENU
- Bands with no dip show HIGH
- Removed from the H4 build to free flash: old classic analyzer panel,
  S21 lab measurements, serial-header console

## DT-0.4.1
- Start-in-Classic shortcut moved to jog up/down at power-on
  (jog press at power-on is the H4's DFU mode)

## DT-0.4
- Portrait full-screen interface, ports on top
- Calibration wizard with port arrow and wrong-part check
- Atkinson Hyperlegible anti-aliased text, five themes

## DT-0.3
- DUDE APPROVED easter egg

## DT-0.2
- 33cm, LoRa 433/868/915, Airband, MURS, Marine, GMRS/FRS presets

## DT-0.1
- Antenna check mode on the classic screen, ham band presets, yellow/black theme
