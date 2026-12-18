# Phosphor on the ESP32-S3-Touch-LCD-7

The firmware, running on the Waveshare ESP32-S3-Touch-LCD-7 (800×480). As in the simulator, the sources in `firmware/`
are compiled unchanged and only the hardware under them is replaced. The 640×172 picture is shown pixel for pixel in
the middle of the panel.

**State: picture and touch.** A touch counts when it starts on the picture: swipe left or right for the next page, up
or down for the volume, tap and hold act on the page. Any touch wakes a dark screen. There are no buttons yet.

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
| `lcd7/src/Chips.cpp`    | I2C replies, clock, battery, motion       |
| `lcd7/src/Services.cpp` | Radio and update check, both off          |
| `lcd7/pio_assets.py`    | Packs the assets, sets the version        |

The panel has two frame buffers in PSRAM, swapped at the end of a refresh so that no picture tears, and sends its lines
through internal RAM. The pixel clock is 14 MHz, which gives 33 refreshes a second.

### Differences from the 3.49 board

- **Brightness** darkens the pixels, because the backlight is only on or off. A new level shows with the next picture.
- **Sound:** there is no speaker. Every radio station reports a failure, and an alarm only blinks.
- **Motion:** there is no sensor. Scenes behave as on a board standing still.
- **Clock:** there is no clock chip. After a power cut it shows the build time until the network is up.
- **Battery** always reads full.
- **Updates** are never offered, because the published releases are for the 3.49 board.

---

## Measuring

`PLATFORMIO_BUILD_FLAGS=-DLCD7_STATS pio run -e phosphor-lcd7 -t upload` logs refreshes and pictures a second every 5 s, and
every touch and lift.

Measured on the board: 33 refreshes a second, also with Wi-Fi saturated; 15 to 19 pictures a second in the ship, fish
tank, fireplace and hourglass, where the firmware asks for 20; about 120 KB of internal RAM free.

---

## Still to do

On-screen buttons for BOOT, PWR, knock, shake and tilt in the free space around the picture.
