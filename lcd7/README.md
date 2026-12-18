# Phosphor on the ESP32-S3-Touch-LCD-7

The firmware, running on the Waveshare ESP32-S3-Touch-LCD-7 (800×480). As in the simulator, the sources in `firmware/`
are compiled unchanged and only the hardware under them is replaced. The 640×172 picture is shown pixel for pixel, with
buttons and a tilt slider under it.

---

## Using it

A touch counts when it starts on the picture: swipe left or right for the next page, up or down for the volume, tap and
hold act on the page. Any touch wakes a dark screen. The controls under the picture stand for the rest of the board:

| Control          | On the 3.49 board                             |
|:-----------------|:----------------------------------------------|
| SCREEN           | PWR tap: screen off                           |
| LIGHT            | BOOT tap: next brightness; stops an alarm     |
| KNOCK            | A knock on the desk                           |
| SHAKE            | A shake                                       |
| TILT and LEVEL   | Turning the board, and standing it up again   |

SCREEN and LIGHT are always short presses. The long ones (power off, Wi-Fi reset) are left out, as a resting palm could
set them off. The tilt stays where it is put until LEVEL or a restart.

---

## Building and flashing

```bash
pio run -e phosphor-lcd7 -t upload --upload-port /dev/cu.usbmodemXXXX
```

This writes the app and the asset pack (it needs `python3` with Pillow, as `build.sh` does). On first start the board
opens the Wi-Fi network `Phosphor-Setup-XXXX`, unless the flash still holds a network from an earlier project. The log
is on the same USB port at 115200 baud. Opening that port may restart the board.

A page can also be changed with `curl -d name=wave http://phosphor-XXXX.local/page`; the names are in `firmware/src/core/net.cpp`.
City, language and the rest are at `http://phosphor-XXXX.local/settings`.

---

## How it works

`lcd7/src/Board.cpp` includes the firmware's own `Touch349Board.cpp` after renaming its hardware calls (`digitalRead`,
`esp_lcd_panel_draw_bitmap`, `ledc_set_duty` and so on) to the functions in `lcd7.h`. Gestures, buttons, the brightness
overlay and the screen-off animation are therefore upstream's code.

| File                    | What it does                              |
|:------------------------|:------------------------------------------|
| `lcd7/src/Board.cpp`    | The firmware's board class, redirected    |
| `lcd7/src/Panel.cpp`    | RGB panel, backlight, CH422G, pins        |
| `lcd7/src/Touch.cpp`    | GT911 touch                               |
| `lcd7/src/Controls.cpp` | Buttons and tilt slider                   |
| `lcd7/src/Motion.cpp`   | The firmware's motion code, redirected    |
| `lcd7/src/Chips.cpp`    | I2C replies, clock, battery, sensor       |
| `lcd7/src/Services.cpp` | Radio and update check, both off          |
| `lcd7/src/Theme.cpp`    | Adds PANEL RAW to the themes              |
| `lcd7/src/Scenes.cpp`   | Puts its pictures under the effects       |
| `lcd7/art/make_raw.py`  | Makes the pictures in `lcd7/assets/`      |
| `lcd7/pio_assets.py`    | Packs the assets, sets the version        |

The picture is drawn into one of two buffers in PSRAM, swapped at the top of a refresh so that nothing tears. The pixel
clock is 14 MHz, which gives 33 refreshes a second.

### Flicker

The panel has no memory: it must be sent every line, all the time, and a line that is late shows as a flicker. Lines go
out from two small buffers of 10 lines in internal RAM, and an interrupt has 585 us to fill one while the other is sent.
Reading PSRAM usually takes half of that, but up to 860 us while something else draws. So the interrupt uses the time it
has left to read up to 24 lines ahead into internal RAM, reads only the picture and the controls, and sends the rest as
black. The processor always runs at 240 MHz, also with the firmware's battery saver on.

| Late fills in 5 s        | No read-ahead | 330 us | 500 us |
|:-------------------------|:--------------|:-------|:-------|
| Clock page               | 51–95         | 0–6    | 0      |
| Pages changing           | –             | 8–9    | 0      |
| Brightness changed often | 117           | 9–12   | 0      |
| `/screen` read nonstop   | 876–908       | 17–39  | 0      |

The columns are how much of its 585 us the interrupt may use to read ahead (`AHEAD_US`). With 330 the reserve ran dry
while pages changed, and as each line was cleared before it was filled, that showed as black lines.

Larger buffers (16 and 20 lines), a faster pixel clock and copying by DMA were measured too, and were no better.

### PANEL RAW

A fifth theme, after AMIGA-STYLE in Settings → Theme, or `POST /cmd` with `name=theme` and `arg=raw`. Its pictures are
640×172 pixels in the panel's own 16-bit color, where the Amiga theme's are 320×86 in 32 colors. Snow, aquarium,
fireplace and sea have one so far; every other page shows the Amiga theme's picture. Digits, text and everything that
moves are drawn as in the Amiga theme, in 2×2 blocks; the figures in the four scenes have more colors.

To the firmware PANEL RAW is the Amiga theme, so `/cmd` also reports it as `amiga`.

To add a picture for another scene, put its original art in `design/retro-proto/`, add its name to `make_raw.py` and run
`python3 lcd7/art/make_raw.py` (needs numpy and Pillow). Each takes 215 KB of the 6 MB asset partition.

### Differences from the 3.49 board

- **Brightness** darkens the pixels, because the backlight is only on or off. A new level shows with the next picture.
- **Sound:** there is no speaker. Every radio station reports a failure, and an alarm only blinks.
- **Motion:** there is no sensor. The controls feed made-up samples to the firmware's own knock and shake detection, which
  may count the start of a shake as a knock too.
- **Clock:** there is no clock chip. After a power cut it shows the build time until the network is up.
- **Battery** always reads full.
- **Updates** are never offered, because the published releases are for the 3.49 board.

---

## Measuring

`PLATFORMIO_BUILD_FLAGS=-DLCD7_STATS pio run -e phosphor-lcd7 -t upload` logs refreshes and pictures a second and late
fills every 5 s, and every touch and lift.

Measured on the board: 33 refreshes a second, also with Wi-Fi saturated; 15 to 19 pictures a second in the ship, fish
tank, fireplace and hourglass, where the firmware asks for 20; about 87 KB of internal RAM free.
