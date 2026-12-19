# Phosphor on the ESP32-S3-Touch-LCD-7

The firmware, running on the Waveshare ESP32-S3-Touch-LCD-7 (800×480). As in the simulator, the sources in `firmware/`
are compiled unchanged and only the hardware under them is replaced. The 640×172 picture is shown pixel for pixel, with
buttons and a tilt slider under it.

New to the board? [BOARD.md](BOARD.md) has its specifications, how to connect it, wiring diagrams and all the pins.

![The whole 7" display: the picture in the middle, the buttons and the tilt slider under it](../media/lcd7/display.webp)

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

## The screens

Shown here in PANEL RAW, the look made for this display. The pictures were read from the board with `GET /screen`, which
returns the picture without the controls. In the one at the top, the controls were added by running their drawing code on
a computer.

| | |
|---|---|
| ![Clock](../media/lcd7/clock.webp) | **Clock.** Hold it to switch the alarm on or off. The alarm blinks, and sounds if you [add a speaker](BOARD.md#sound): tap for ten more minutes, hold or press LIGHT to stop it. |
| ![Timer](../media/lcd7/timer.webp) | **Timer.** Tap the buttons for 1, 5 or 10 minutes, tap elsewhere to start or pause, hold to reset. The rocket takes off at zero. |
| ![Focus timer](../media/lcd7/study.webp) | **Focus timer.** Pomodoro rounds. Tap to start or pause, hold to reset. |
| ![Sitting](../media/lcd7/move.webp) | **Move, sitting.** 25 minutes at the desk. |
| ![Walking](../media/lcd7/walk.webp) | **Move, walking.** Then 5 minutes through the park. |
| ![Radio](../media/lcd7/radio.webp) | **Radio.** Shows the stations, but cannot play them on this board. |
| ![Tools](../media/lcd7/tools.webp) | **Tools.** Level and coin flip take their motion from TILT and SHAKE. |
| ![Settings](../media/lcd7/settings.webp) | **Settings.** PANEL RAW is in the list of themes. |

### Weather

![Clear day and night, partly cloudy day and night, cloudy, drizzle, snow and storm](../media/lcd7/skies.webp)

The sky follows the weather and the time of day. To see one without waiting for it:
`curl -d name=sky -d arg=9 http://phosphor-XXXX.local/cmd`, with 1 (clear) to 9 (storm), an `n` after it for night, and
`-1` for the real sky.

### Scenes

![Snowy cabin, fish tank, fireplace, lighthouse, ship and hourglass](../media/lcd7/scenes.webp)

SHAKE stirs the snow, TILT leans the sea under the ship, rolls a ball of yarn to the cat and turns the hourglass over.
Tap and hold work as on the 3.49 board.

### Play

![Lighthouse Keeper, 21, Runner and the coin flip](../media/lcd7/play.webp)

In 21, KNOCK is the knuckle on the table: once to stand, twice to hit. Lighthouse Keeper and Runner need only the touch
screen. These have no pictures of their own in PANEL RAW and look as in the Amiga theme.

### One page, five looks

![A storm in the VFD, C64, Amiga and 2600 looks and in PANEL RAW](../media/lcd7/looks.webp)

The four looks of the 3.49 board, and PANEL RAW last.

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
| `lcd7/src/Chips.cpp`    | I2C chips, real or made up                |
| `lcd7/src/Clock.cpp`    | Clock chip, or a count of seconds         |
| `lcd7/src/Battery.cpp`  | Battery voltage, or always full           |
| `lcd7/src/Radio.cpp`    | The firmware's radio, on the card's pins  |
| `lcd7/src/Services.cpp` | Update check, off                         |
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

Saving a setting was a second cause. While flash is erased or written the core blocks every interrupt, for up to 16 ms, and
three saves made 85 fills late. So each one now waits for the pause between two refreshes, and that pause is made longer,
from 2.7 to 32 ms, by giving the panel more empty lines to count. The panel keeps its picture meanwhile. With that no fill
was late in any test, also with saves, pages, themes, stations and brightness changing together. A save takes about a
quarter of a second. Firmware and asset updates are not held, and flicker.

### PANEL RAW

A fifth theme, after AMIGA-STYLE in Settings → Theme, or `POST /cmd` with `name=theme` and `arg=raw`. Its backgrounds
are 640×172 pixels in the panel's own 16-bit color, where the Amiga theme's are 320×86 in 32 colors. Every background
has one. Digits, text, the ship, the blackjack dealer and everything that moves are drawn as in the Amiga theme, in 2×2
blocks; the figures in the snow, aquarium, fire and sea scenes have more colors.

To the firmware PANEL RAW is the Amiga theme, so `/cmd` also reports it as `amiga`.

Snow, aquarium, fire and sea come from upstream's original art. The others were made by an image model; `lcd7/art/` has
each with its prompt. Most were repainted from the Amiga picture, with its top and bottom rows repeated to fill 3:1, so
that the steam, the rocket and the walker still land in the right places. `world`, `sky_clear` and `sky_stars` were made
from the prompt alone. `python3 lcd7/art/make_raw.py` (needs numpy and Pillow) turns the art into the pictures.

Each picture takes 215 KB, and the asset partition is now 82% full: there is room for about five more.

### Differences from the 3.49 board

The missing parts can be added: [BOARD.md](BOARD.md#adding-what-it-lacks) says which to buy and how to wire them. Phosphor
uses them when they are there.

- **Brightness** darkens the pixels, because the backlight is only on or off. A new level shows with the next picture.
- **Sound** needs an amplifier and a speaker on the TF card slot. Without them the radio still plays, unheard, as nothing
  can tell that they are missing. Stations at 128 kbit/s play without gaps. One at 320 kbit/s (NIGHTRIDE FM) breaks up when
  its server is far away: this core accepts only 5.7 KB before it has to answer.
- **Motion:** there is no sensor. The controls feed made-up samples to the firmware's own knock and shake detection, which
  may count the start of a shake as a knock too.
- **Clock:** there is no clock chip. After a power cut it counts from 1 January 1970 until the network is up.
- **Battery** always reads full, unless it is wired to be measured.
- **Updates** are never offered, because the published releases are for the 3.49 board.

---

## Measuring

`PLATFORMIO_BUILD_FLAGS=-DLCD7_STATS pio run -e phosphor-lcd7 -t upload` logs refreshes and pictures a second and late
fills every 5 s, how often and how long the pause was held for flash, and every touch and lift.

Measured on the board: 33 refreshes a second, also with Wi-Fi saturated; 15 to 19 pictures a second in the ship, fish
tank, fireplace and hourglass, where the firmware asks for 20; about 30 KB of internal RAM free,
while the radio plays too. No fill was late while the radio played and the station, page or brightness changed.
