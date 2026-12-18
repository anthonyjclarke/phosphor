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

## When the firmware changes

A new source file under `firmware/src/boards/touch349` is picked up by itself. If the firmware starts using an SDK
function the simulator does not have yet, the build stops at that name: declare it in `sim/shim/sim.h` and give it a
browser meaning in `sim/src`. A new SDK header needs a one-line file in `sim/shim` that includes `sim.h`.
