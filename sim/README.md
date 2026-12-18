# Phosphor simulator

The firmware, running in a web browser on your computer. No board is needed.

It is not a remake of the pages. `sim/build.sh` compiles the firmware's own source files (`firmware/`) to
WebAssembly, unchanged, and puts a pretend board around them: the panel is a canvas, the touch controller answers
with the mouse, the motion sensor reports the tilt slider. A change to a page, a scene or a game shows up here after
a rebuild, and the same sources still build for the real board with `build.sh` or PlatformIO.

---

## Running it

You need the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html) (`emcc` on the `PATH`, or
installed in `~/emsdk`), `python3` with Pillow, and U8g2 2.36.18, which `build.sh`, `arduino-cli lib install` or a
PlatformIO build of this project already fetched.

```bash
sim/run.sh
```

That builds what changed and serves the result at `http://localhost:8349`, to this computer only. The first build
takes a few minutes, later ones seconds. `sim/build.sh` builds without serving; the result, `sim/build/site`, is a
folder of static files that any web server can host.

---

## Using it

| On the board                 | In the simulator                              |
|:-----------------------------|:----------------------------------------------|
| Touch, swipe, hold           | Mouse or finger on the picture                |
| Swipe between pages          | Also `←` `→`; `↑` `↓` for the volume          |
| BOOT and PWR on the back     | The two buttons; hold them as on the board    |
| Knock on the desk, shake     | Knock and Shake                               |
| Turn or lean the board       | The Tilt slider (hourglass, level, lava)      |
| The settings web page        | Settings, the board's own page                |
| Flash, settings file, NVS    | The browser's storage; Erase clears it        |
| Serial monitor               | The browser console                           |

The radio plays real stations through the browser, after the first click on the page. Weather and the city search
use the same services as the board, so the computer must be online for those.

---

## What is real and what is not

Real, compiled from `firmware/` as it is: every page, scene, game and tool, the themes, the settings, the alarm and
timers, the weather client, gestures, button handling, knock and shake detection, the backlight levels and the
power-on and power-off animations (`Touch349Board.cpp` included).

Stood in for, in `sim/src`: the chips (`sim_board.cpp`), the Arduino core and FreeRTOS (`sim_core.cpp`), and the
five firmware files that are nothing but radio hardware or network server (`sim_services.cpp`): `net.cpp`,
`Audio.cpp`, `UpdateCheck.cpp`, `Improv.cpp` and `gadget/Radio.cpp`. `sim/shim/sim.h` declares the SDK names the
firmware uses.

So these differ from a board. There is no Wi-Fi setup, no OTA update and no HTTP API beyond what the settings page
needs. The radio shows no song titles, and for a station that does not let web pages read its sound the spectrum
and the beat are made up. The battery always reads full, on the cable. Timing is the browser's: a hidden tab runs
slowly. Nothing here says how fast or how memory-hungry a change is on the ESP32.

---

## How it is built

`sim/build.sh` does four things, and repeats only the ones whose inputs changed.

1. It compiles the firmware with `em++`: `firmware/firmware.ino` (as C++, with `Arduino.h` included first),
   `src/core/Assets.cpp`, everything in `src/boards/touch349` and its `gadget` folder except `Radio.cpp`, the QRCode
   library and U8g2. The include path puts `sim/shim` first, so `#include <Arduino.h>`, `<Preferences.h>`,
   `"driver/ledc.h"` and the rest find the simulator's headers, not the ESP32 SDK's. The defines are the board
   build's: `BOARD_TOUCH349`, and `FW_VERSION` from `git describe` with `-sim` added.
2. It compiles `sim/src/*.cpp`, the pretend board, in place of the files left out.
3. It packs `assets/` with `tools/pack_assets.py`, exactly as the board build does, and embeds the result in the
   program, where it stands for the board's `assets` flash partition.
4. It links `phosphor.js` and `phosphor.wasm` with Asyncify, and copies them with `sim/web/*` to `sim/build/site`.

Objects are kept in `sim/build/obj` and compiled in parallel. `sim/build.sh clean` removes `sim/build`, which is
not committed.

To install Emscripten where the script looks for it (it was written against 7.0.5):

```bash
git clone https://github.com/emscripten-core/emsdk.git ~/emsdk
```

```bash
cd ~/emsdk && ./emsdk install latest && ./emsdk activate latest
```

| Path                       | What it holds                            |
|:---------------------------|:-----------------------------------------|
| `sim/build.sh`             | Compiles and links                       |
| `sim/run.sh`               | Builds, then serves on port 8349         |
| `sim/shim/sim.h`           | Every SDK name the firmware uses         |
| `sim/shim/**/*.h`          | One-line headers that include `sim.h`    |
| `sim/src/sim_core.cpp`     | Arduino core, tasks, storage, HTTP       |
| `sim/src/sim_board.cpp`    | The chips, pins, panel and assets        |
| `sim/src/sim_services.cpp` | Network, radio, audio, update check      |
| `sim/web/index.html`       | The page                                 |
| `sim/web/sim.js`           | Controls, sound, the link to the program |

---

## How it works

### The pretend board

Each piece of hardware is stood in for at the lowest level that is practical, so the firmware's own driver code
runs above it. Touch is the example: the simulator does not hand the firmware a touch point, it answers the I2C
read the firmware's touch driver makes, in the controller's own byte layout.

| Hardware                      | What answers in the simulator             |
|:------------------------------|:------------------------------------------|
| AXS15231B panel, 172×640      | `esp_lcd_panel_draw_bitmap` to a canvas   |
| Touch controller, I2C `0x3b`  | A reply built from the mouse position     |
| QMI8658 motion sensor, `0x6b` | Samples made from tilt, shake and knock   |
| TCA9554 expander, `0x20`      | A register store                          |
| BOOT (pin 0), PWR (pin 16)    | `digitalRead` is low while held           |
| Backlight (LEDC duty)         | The picture's brightness                  |
| RTC                           | The browser's clock                       |
| Battery ADC                   | Always 4.18 V, 100 %, charging            |
| `assets` flash partition      | The embedded `assets.bin`                 |
| NVS and the FAT settings file | `localStorage`, keys under `phosphor/`    |
| `HTTPClient`                  | The browser's `fetch`                     |
| Wi-Fi                         | Always connected                          |

The panel is mounted sideways on the board, so the firmware sends a 172×640 picture; the draw call turns it back to
640×172, converts RGB565 to RGBA and tells the firmware the flush is done. The motion sensor reports raw counts at
±2 g: at rest the board leans back on its stand, the Tilt slider turns gravity around the screen, Shake is 0.9 s of
6 Hz swinging and Knock is a three-sample bump. The firmware's own detection decides what those mean.

### One thread

A browser page has one thread, and the firmware expects several tasks and a `loop()` that never returns. `delay()`
is where both are settled: it gives the browser its turn (Asyncify's `emscripten_sleep`) and runs the firmware's
FreeRTOS tasks, which are fibers here and switch only when they wait. Semaphores are counters. `main()` calls
`setup()` and then `loop()` forever, as the Arduino core does.

### The page and the program

The page calls a few exported functions, `sim_touch`, `sim_button`, `sim_tilt`, `sim_shake` and `sim_knock`. They
only set variables, so they are safe at any moment. The program calls back with `Module.simPresent` (a finished
frame), `Module.simBacklight` and `Module.simRadio`. Anything that has to run firmware code, such as saving the
settings, is queued with `Module.simCall` and answered from `Net_Loop`, on the firmware's own loop.

The Settings button shows the page the board itself serves (`settingsPage()` in the firmware), in a frame whose
`fetch` is pointed at `Module.simCall` in place of the board's `/api/settings` and `/cmd`.

### Time, radio

The clock is the browser's, but the time zone is the configured city's: `localtime_r` is redirected in `sim.h` and
uses the offset from the POSIX zone string the firmware sets. The radio is an `<audio>` element playing the
station's stream. Where the station allows it, a Web Audio analyser feeds the spectrum, the VU meter and the beat
in the firmware's units (levels 0..10, trace -100..100); elsewhere those are made up.

---

## What has been checked

Checked by hand in a browser: the firmware boots and loads its 82 assets; every page, scene, the Tools and Play
menus and the on-board settings draw; taps, swipes, BOOT (brightness) and PWR (screen off, touch wakes); Tilt in
the hourglass and the spirit level, Shake in Coin, Knock in 21; a live radio station with a real spectrum; and
choosing a city on the settings page, which the clock and weather follow and which survives a reload.

Not checked: Lighthouse Keeper and Runner, an alarm ringing, the themes other than VFD, holding PWR to power off,
and a build from clean. Nothing in this fork has been run on a real board.

---

## When the firmware changes

A new source file under `firmware/src/boards/touch349` is picked up by itself. If the firmware starts using an SDK
function the simulator does not have yet, the build stops at that name: declare it in `sim/shim/sim.h` and give it a
browser meaning in `sim/src`. A new SDK header needs a one-line file in `sim/shim` that includes `sim.h`.
