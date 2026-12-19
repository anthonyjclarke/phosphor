# Phosphor (fork)

Fork of `melihkoray/phosphor` (remote `upstream`) with a browser simulator added in `sim/`. The firmware targets the
Waveshare ESP32-S3-Touch-LCD-3.49: ESP32-S3, 16 MB flash, 8 MB OPI PSRAM, AXS15231B 172×640 QSPI panel used as a
640×172 landscape strip. Not a CYD: none of the TFT_eSPI or CYD rules apply here. I do not own this board, so
changes to it are checked in the simulator. I do own an ESP32-S3-Touch-LCD-7, which `lcd7/` runs the firmware on.

---

## Conventions that differ from my other projects

This is upstream's code base, so follow its style, not the global rules: logging is plain `Serial.printf` (there is
no `debug.h`), constants live as `#define` or `constexpr` at the top of each `.cpp` (no `config.h`), NTP is
`configTzTime` (no ezTime), settings are a text file on FAT plus NVS. Comments explain why, in full sentences.

`firmware/` is identical to upstream and should stay that way unless a firmware change is the task: the fork's own
work lives in `sim/` and `lcd7/`, so merges from `upstream/main` stay trivial.

---

## Building

`build.sh` (arduino-cli, core 3.3.12) is what CI and the web installer use. `platformio.ini` mirrors it; when one
changes (defines, library versions, partitions), change the other. `pio run` does not build the asset pack.

`sim/build.sh` builds the simulator with Emscripten, installed as the emsdk in `~/emsdk` (Homebrew's emscripten does
not install on this Intel Mac). `sim/run.sh` builds and serves it on port 8349; `.claude/launch.json` has it as
`phosphor-sim`.

---

## Simulator: rules that are not obvious from the code

- Never edit a firmware file to make it compile or behave in the simulator, and no `#ifdef` for it in `firmware/`.
  A missing SDK name is declared in `sim/shim/sim.h` and implemented in `sim/src`.
- Stand in for hardware at the lowest level that is practical (a chip's I2C reply, a pin level, the panel's
  `esp_lcd_panel_draw_bitmap`), so the firmware's own driver, gesture and motion code runs. Only files that are all
  hardware or server are replaced whole: `net.cpp`, `Audio.cpp`, `UpdateCheck.cpp`, `Improv.cpp`, `hw/*`,
  `gadget/Radio.cpp`, `ExternLib`. A replacement keeps the firmware's header.
- One thread. `delay()` is where the browser gets its turn (Asyncify) and where the firmware's tasks, which are
  fibers, run. A task must wait with `delay`/`vTaskDelay`, never `emscripten_sleep`. JavaScript may call the
  `sim_*` exports at any time, but they only set variables; anything that calls board or gadget code goes through
  `Module.simCall` and is answered in `Net_Loop`.
- The firmware's values keep their units across the boundary: radio levels are 0..10, the trace is -100..100, the
  accelerometer is raw QMI8658 counts at ±2 g. Check the firmware file being replaced before inventing a range.
- `localtime_r` is redirected in `sim.h`: the board's time zone is the configured city's, not the computer's.

---

## 7" board (`lcd7/`)

- Pins, connectors and wiring are in `lcd7/BOARD.md`, from the V1.2 schematic. A change there needs the same change in the
  `media/lcd7/*.svg` drawings and in the comment at the top of `lcd7.h`.
- The simulator's rule holds here too: no firmware edits. `Board.cpp` includes upstream's `Touch349Board.cpp` with its
  hardware calls renamed; a new hardware call upstream needs a new rename there.
- On-screen BOOT and PWR are short presses only, never holds: a palm must not be able to wipe the Wi-Fi.
- The 3.49 board's pin numbers are picture data on this one (GPIO 0 = BOOT = D6). Never let one reach the chip: a low
  BOOT for 5 s wipes the Wi-Fi.
- PANEL RAW (`Theme.cpp`, `Scenes.cpp`) reports itself as `theme::AMIGA`, as about 150 places draw by theme. Do not add an
  id to the enum: some tables are indexed by it. Its flag is NVS `theme`/`raw`.
- Sound: `Radio.cpp` sends upstream's radio to GPIO 12/11/13. Keep its smaller I2S buffers (with the library's own, Wi-Fi
  has no RAM to start), Wi-Fi sleep off (stations starve) and the paced `memset` (a late line at every connect).
- Motion, clock and battery are detected at boot (`Chips.cpp`, `Clock.cpp`, `Battery.cpp`). I have none of the parts yet, so
  every change must keep working with nothing fitted.
- Keep `UpdateCheck.cpp` replaced: upstream's releases are for the other board.
- Flicker is a bounce buffer filled late. Keep the pixel clock at 14 MHz, the CPU at 240 and the read-ahead in
  `Panel.cpp` (`AHEAD_US` 500). After a change there `late` must stay 0 with `-DLCD7_STATS` while pages and brightness
  change and settings are saved, not only on a still page. Flash writes block the fills, so they wait for a lengthened pause
  between refreshes (`waitForPause`, the `esp_flash_*` wraps). Opening the USB port restarts the board. The USB port is UART0, so `CDC_ON_BOOT=0`.

---

## NVS

Namespace `rlcd`: `name`, `tz`, `bright`, `inverted`, `volume`, plus the gadget's own keys in `Gadget.cpp`. In the
simulator NVS and the settings file are `localStorage` entries under `phosphor/`.
