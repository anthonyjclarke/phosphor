# Changelog

Changes in this fork. Upstream's own history is in its releases and in `README.md` ("New in ...").

---

## [Unreleased] 18-12-2026

### Added

- `lcd7/` and the PlatformIO environment `phosphor-lcd7`: the firmware on the Waveshare ESP32-S3-Touch-LCD-7, with its
  sources unchanged. All pages, touch, and on-screen controls for the buttons, knock, shake and tilt;
  no sound. See `lcd7/README.md`.
- `lcd7/`: a fifth theme, PANEL RAW, with the snow, aquarium, fireplace and sea pictures at the panel's full resolution
  and colors. The other pages show the Amiga theme's pictures.
- `sim/`: a simulator that runs the firmware in a web browser, without a board. The firmware's own sources are
  compiled to WebAssembly unchanged; the panel, touch, buttons, motion sensor, storage, clock and radio are stood in
  for. Run `sim/run.sh` and open `http://localhost:8349`. See `sim/README.md`.
- `platformio.ini`, mirroring `build.sh`, so the firmware also builds from PlatformIO.
- `CLAUDE.md`, `CHANGELOG.md`.

### Changed

- `README.md`: a short section pointing to the simulator.
- `.gitignore`: PlatformIO's build folder and editor files.

### Fixed

- `lcd7/`: black lines while pages or the brightness change. The read-ahead gets more time, and a line is no longer
  cleared before it is filled.
- `lcd7/`: flicker on the 7" panel. Its line buffers were often filled too late from PSRAM; lines are now read ahead into
  internal RAM, and the battery saver no longer slows the processor on this board.
