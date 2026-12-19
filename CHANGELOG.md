# Changelog

Changes in this fork. Upstream's own history is in its releases and in `README.md` ("New in ...").

---

## [Unreleased] 20-12-2026

### Added

- `lcd7/` and the PlatformIO environment `phosphor-lcd7`: the firmware on the Waveshare ESP32-S3-Touch-LCD-7, with its
  sources unchanged. All pages, touch, and on-screen controls for the buttons, knock, shake and tilt.
  See `lcd7/README.md`.
- `lcd7/`: sound. The radio, alarms and beeps play on an I2S amplifier (MAX98357A) wired to the TF card slot. Wi-Fi no
  longer sleeps, as stations then arrive too slowly.
- `lcd7/`: a QMI8658 motion sensor, a PCF85063A clock and the battery voltage are used when they are wired to the board, and
  made up as before when not.
- `lcd7/BOARD.md`: how to buy and wire the parts this board lacks: sound, motion, clock and battery level.
- `lcd7/`: a fifth theme, PANEL RAW: the Amiga theme with every background at the panel's full resolution and colors.
- `sim/`: a simulator that runs the firmware in a web browser, without a board. The firmware's own sources are
  compiled to WebAssembly unchanged; the panel, touch, buttons, motion sensor, storage, clock and radio are stood in
  for. Run `sim/run.sh` and open `http://localhost:8349`. See `sim/README.md`.
- `platformio.ini`, mirroring `build.sh`, so the firmware also builds from PlatformIO.
- `CLAUDE.md`, `CHANGELOG.md`.

### Changed

- `README.md`: a short section pointing to the simulator.
- `.gitignore`: PlatformIO's build folder and editor files.

### Fixed

- `lcd7/`: flicker when a setting is saved. Writing flash stops the panel's line buffers from being filled, so it now waits
  for a pause between two refreshes, made long enough for it.
- `lcd7/`: black lines while pages or the brightness change. The read-ahead gets more time, and a line is no longer
  cleared before it is filled.
- `lcd7/`: flicker on the 7" panel. Its line buffers were often filled too late from PSRAM; lines are now read ahead into
  internal RAM, and the battery saver no longer slows the processor on this board.
