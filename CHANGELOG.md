# Changelog

Changes in this fork. Upstream's own history is in its releases and in `README.md` ("New in ...").

---

## [Unreleased] 18-12-2026

### Added

- `sim/`: a simulator that runs the firmware in a web browser, without a board. The firmware's own sources are
  compiled to WebAssembly unchanged; the panel, touch, buttons, motion sensor, storage, clock and radio are stood in
  for. Run `sim/run.sh` and open `http://localhost:8349`. See `sim/README.md`.
- `platformio.ini`, mirroring `build.sh`, so the firmware also builds from PlatformIO.
- `CLAUDE.md`, `CHANGELOG.md`.

### Changed

- `README.md`: a short section pointing to the simulator.
- `.gitignore`: PlatformIO's build folder and editor files.
