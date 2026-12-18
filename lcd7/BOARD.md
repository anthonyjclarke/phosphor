# The ESP32-S3-Touch-LCD-7 board

What the Waveshare ESP32-S3-Touch-LCD-7 is, how to connect it and how to use it. [README.md](README.md) is about the
firmware on it.

Pins and connectors come from Waveshare's schematic for **V1.2** and their documentation (links at the end). The version
is printed on the back after the name (`VER1.2`). On another version, check the print next to a connector before wiring
to it. The 1024×600 **7B** is a different board.

Tried with Phosphor: the display, touch, the UART1 socket and Wi-Fi. The battery, the USB socket, the card slot and the
headers are described from the documents and have not been tried.

---

## Specifications

| Part             | Detail                                        |
|:-----------------|:----------------------------------------------|
| Processor        | ESP32-S3, two LX7 cores, 240 MHz              |
| Memory           | 16 MB flash, 8 MB PSRAM (OPI), 512 KB SRAM    |
| Wireless         | Wi-Fi 2.4 GHz b/g/n, Bluetooth 5 LE           |
| Display          | 7" IPS, 800×480, 16-bit RGB, 65K colors       |
| Viewing          | 170°, 345 cd/m²; backlight on or off only     |
| Touch            | GT911, capacitive, 5 fingers, I2C             |
| I/O expander     | CH422G, I2C                                   |
| USB to serial    | CH343                                         |
| Power            | 5 V over USB-C, 450 mA                        |
| Battery          | One 3.7 V Li cell, charged at 580 mA          |
| Size             | 192.96 × 110.76 mm with the touch glass       |
| Temperature      | 0–65 °C                                       |

It has no speaker, microphone, motion sensor or clock chip: see [Adding what it lacks](#adding-what-it-lacks).

---

## Connecting it

![Computer or charger to the UART1 socket, the switch on UART1, an optional battery, Wi-Fi](../media/lcd7/connect.svg)

Phosphor needs one cable and nothing else.

1. Slide the **UART1 / UART2** switch to **UART1**. On UART2 the computer cannot reach the processor.
2. Put a USB-C **data** cable from the computer into the socket marked **UART1**, not the one marked USB.
3. Find the port: `/dev/cu.usbmodem…` on a Mac, `COMx` on Windows (which may need WCH's CH343 driver), `/dev/ttyACM0`
   on Linux.
4. Flash it. This replaces what is on the board:

   ```bash
   pio run -e phosphor-lcd7 -t upload --upload-port /dev/cu.usbmodemXXXX
   ```

5. Join the Wi-Fi network `Phosphor-Setup-XXXX` with your phone and pick your home network (2.4 GHz only).
6. From then on any 5 V USB charger in the same socket will do; take one of 2 A if a battery is charging too.

### Battery

Optional; it keeps the board running without a cable. Use a single 3.7 V lithium cell under 2000 mAh with a PH2.0 plug.

> [!WARNING]
> Plugs are not all wired alike. Compare the battery's red and black wires with the **+** and **−** printed next to the
> socket before you plug it in. Reversed, it can destroy the board.

Going by the schematic, it charges only from the UART1 socket: the USB socket powers the board but not the charger. The
CHARGE light is on while it charges, DONE when it is full. The processor has no way to measure the battery, so Phosphor
always shows it as full; [one wire](#battery-level) can change that.

---

## The back of the board

![Map of the back of the board, with the parts numbered](../media/lcd7/board-map.svg)

| No. | Part                  | Use                                        |
|:----|:----------------------|:-------------------------------------------|
| 1   | UART1 USB-C           | Flashing, log, power, charging             |
| 2   | USB USB-C             | The processor's own USB; power             |
| 3   | UART2 header          | Serial port for another device             |
| 4   | TF card slot          | Card over SPI; not used by Phosphor        |
| 5   | ESP32-S3 module       | Keep metal away from its antenna           |
| 6   | I2C voltage jumper    | 3V3 (as delivered) or 5V on that header    |
| 7   | Sensor AD header      | One analog input                           |
| 8   | CAN header            | CAN bus                                    |
| 9   | I2C header            | Sensors and other I2C parts                |
| 10  | RS-485 header         | RS-485 bus                                 |
| 11  | Battery socket        | See above                                  |
| 12  | LEDs                  | DONE, CHARGE, POWER                        |
| 13  | RESET                 | Restarts the board                         |
| 14  | BOOT                  | Held during a reset: ready to be flashed   |
| 15  | UART1 / UART2 switch  | Which one reaches the processor            |
| 16  | 120R jumpers          | End resistor of the RS-485 and CAN lines   |

RESET and BOOT are the board's own. Phosphor's SCREEN and LIGHT buttons are on the glass; it does not read
BOOT.

The small trimmer marked VCOM sets a display voltage. Leave it alone.

---

## Wiring the headers

![I2C, Sensor AD, UART2, RS-485 and CAN, each wired to a device](../media/lcd7/wiring.svg)

Phosphor uses none of these yet, so nothing you connect will show on its pages: they are for your own code, and for the
parts in the next section. Unplug the
power, battery included, before wiring. The colors are the drawing's; a ready-made cable may have others.

| Header    | Pins, top to bottom   | GPIO                                  |
|:----------|:----------------------|:--------------------------------------|
| I2C       | SCL, SDA, GND, VCC    | SCL 9, SDA 8                          |
| Sensor AD | AD, GND, 3V3          | 6                                     |
| UART2     | 3V3, GND, RXD, TXD    | RXD 44, TXD 43                        |
| RS-485    | B, A                  | TX 15, RX 16                          |
| CAN       | H, L                  | TX 20, RX 19                          |

- **I2C** is shared with the touch controller and the expander. Between them they take addresses 0x20–0x27, 0x30–0x3F
  and 0x5D, so a sensor must use another one. The jumper sets the voltage for VCC and for both signals.
- **Sensor AD** goes straight to the processor: 3.3 V at most.
- **UART2** is the processor's only serial port, the one the log and flashing use. Cross the wires, RXD to TXD, and
  slide the switch back to UART1 to flash.
- **RS-485** switches between sending and receiving by itself.
- **CAN** shares its two pins with the USB socket. The expander's EXIO5 chooses: high for CAN, low for USB. Phosphor sets
  it high, so while it runs the USB socket gives power but no data.
- **120R jumpers:** the resistor belongs at the two ends of a line. Move the jumper to NC on every board in between.

---

## Adding what it lacks

![Where the sound, motion, clock and battery parts connect](../media/lcd7/add-map.svg)

Phosphor was written for a board with more on it. This is what is missing here, and what can be done about it:

| On the 3.49 board        | Here, without it                       | Part to add              |
|:-------------------------|:---------------------------------------|:-------------------------|
| Sound chip and speaker   | No radio, beeps or alarm sound         | I2S amplifier, speaker   |
| Motion sensor            | KNOCK, SHAKE and TILT on the glass     | QMI8658 module           |
| Clock chip               | Wrong time until the network is up     | PCF85063A, coin cell     |
| Battery measurement      | Always shown as full                   | One soldered wire        |
| PWR and BOOT on the back | SCREEN and LIGHT on the glass          | Nothing                  |
| Backlight that dims      | Pixels are darkened instead            | Nothing                  |
| Battery power-off        | Unplug it                              | Switch in the red wire   |
| Microphones              | Nothing: Phosphor has no code for them | Nothing                  |

> [!IMPORTANT]
> **The parts do nothing yet.** Phosphor's build for this board answers for the missing chips in software
> (`lcd7/src/Services.cpp` and `Chips.cpp`) and has to be taught to use real ones. The wiring below was worked out from
> the schematic and the makers' documents and has not been built.

The amplifier, the sensor and the clock can be fitted on their own, in any order. Unplug USB and the battery first.

### What to buy

| Part                     | Example                                                                | Check when buying another    |
|:-------------------------|:-----------------------------------------------------------------------|:-----------------------------|
| Amplifier                | [Adafruit MAX98357A, 3006](https://www.adafruit.com/product/3006)      | MAX98357A, with 3.3 V input  |
| Speaker                  | Any small one                                                          | 8 Ω, 1 W or more             |
| Way into the card slot   | [SparkFun microSD Sniffer](https://www.sparkfun.com/products/9419)     | Brings out CLK, CMD and DAT0 |
| Motion sensor            | [CIC QMI8658 breakout][qmi]                                            | QMI8658 at address 0x6B      |
| Clock                    | [Soldered PCF85063A][rtc]                                              | PCF85063A, battery holder    |
| Cables                   | 2.0 mm 4-pin plug to loose wires, for I2C and UART2                    | Pin order: see above         |

[qmi]: https://www.analoglamb.com/products/cic-qmi8658-breakout-six-axis-imu-sensor-breakout
[rtc]: https://thepihut.com/products/real-time-clock-rtc-pcf85063a-breakout

Modules often come with loose pins, so expect a little soldering. Take the same two chips as the 3.49 board, the QMI8658
and the PCF85063A: the firmware already has the code for them. The common MPU6050 and DS3231 would each need a driver.

### Sound

![TF card contacts and UART2 power to a MAX98357A amplifier and a speaker](../media/lcd7/add-sound.svg)

An I2S amplifier needs three signals, and the display leaves no pin free. The TF card slot has exactly three, and
Phosphor does not use a card. A sniffer goes into the slot like a card and brings its contacts out to pins.

| Amplifier | Connect to                    | GPIO  |
|:----------|:------------------------------|:------|
| BCLK      | Card contact 5, CLK           | 12    |
| LRC       | Card contact 3, CMD           | 11    |
| DIN       | Card contact 7, DAT0          | 13    |
| GND       | Card contact 6 and UART2 GND  | –     |
| Vin       | UART2 3V3                     | –     |
| GAIN, SD  | Leave open                    | –     |

- Go by the contact numbers if the adapter is labelled differently. Leave the slot of the sniffer empty.
- The speaker goes between **+** and **−** of the amplifier. Neither wire may touch ground.
- At 3.3 V an 8 Ω speaker gets about 0.6 W, enough for a desk. That supply also feeds the processor, so do not use a 4 Ω
  speaker, which draws twice as much.
- For more volume the amplifier can run on 5 V (1.4 W): take Vin from VCC on the I2C header with its jumper on **5V**. Only
  do this with **nothing else** on that header, as the jumper raises its signals to 5 V too.
- Keep the three signal wires short, 10 cm or so.

The other pins that reach a header are worse: GPIO 43 and 44 carry the log and flashing, 15 and 16 end in the RS-485 chip,
and 19 and 20 are only two.

### Motion and clock

![Clock and motion modules side by side on the I2C header, the battery wire, and how the sensor sits](../media/lcd7/add-sensors.svg)

Both modules share the four wires of the I2C header. Leave its jumper on **3V3**: the motion sensor takes 3.6 V at most.
Their addresses, 0x51 and 0x6B, are free. Leave the modules' other pins open, and put a coin cell in the clock.

The motion sensor must be fixed to the board or its case, with its X, Y and Z arrows as in the drawing: the chip faces the
glass and Y points down. On loose wires it feels neither a knock nor the tilt.

### Battery level

Only useful with a battery. The test point **TP1**, in the middle of the right half of the board, carries a third of the
battery's voltage, 1.4 V when full. Solder a thin wire from it to the **AD** pin of the Sensor AD header (GPIO 6). It is
the same ratio as on the 3.49 board.

---

## Inside

![Block diagram: what is wired to which pin of the ESP32-S3](../media/lcd7/inside.svg)

| Signal           | GPIO                                          |
|:-----------------|:----------------------------------------------|
| Red R3–R7        | 1, 2, 42, 41, 40                              |
| Green G2–G7      | 39, 0, 45, 48, 47, 21                         |
| Blue B3–B7       | 14, 38, 18, 17, 10                            |
| Display timing   | HSYNC 46, VSYNC 3, DE 5, PCLK 7               |
| Touch            | INT 4, SDA 8, SCL 9                           |
| TF card          | MOSI 11, SCK 12, MISO 13                      |
| Serial           | TX 43, RX 44                                  |

| Expander pin | Signal                  | Phosphor sets it to              |
|:-------------|:------------------------|:---------------------------------|
| EXIO1        | Touch reset             | High, after a reset pulse        |
| EXIO2        | Backlight               | High for on                      |
| EXIO3        | Display reset           | High, after a reset pulse        |
| EXIO4        | TF card select          | High: not selected               |
| EXIO5        | USB or CAN              | High: CAN                        |
| EXIO6        | Display power           | High: on                         |

No pin is free: the display takes 20, and the rest go to the parts above. GPIO 6 (Sensor AD) is the only one with
nothing attached on the board. GPIO 0 is both the BOOT button and a green line of the display, so it cannot be read as a
button while the picture is on.

---

## Using it every day

Phosphor runs as soon as there is power. Swipe on the picture for the next page; the buttons under it and every page are
in [README.md](README.md#using-it). To turn the display off, tap SCREEN; any touch wakes it. There is no power button:
unplug it.

## When something is wrong

- **No port on the computer:** check the switch is on UART1 and the cable is in UART1, then try another cable, as many
  only charge.
- **Flashing does not start:** hold BOOT, tap RESET, let go of BOOT and flash again. Tap RESET when it is done.
- **Touch does not answer:** unplug the board for a few seconds, battery too. A reset does not cut the touch chip's power.
- **The display is dark but POWER is on:** touch the glass, as the screen may be off.
- **The picture flickers:** read [Flicker](README.md#flicker) before changing anything in `Panel.cpp`.
- **The log:** 115200 baud on the UART1 socket. Opening it may restart the board.

---

## Sources

- [Waveshare documentation](https://docs.waveshare.com/ESP32-S3-Touch-LCD-7) and [wiki](https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-7)
- [Schematic V1.2 (PDF)](https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-7/ESP32-S3-Touch-LCD-7-Sch.pdf), with the
  layout of the back on page 2
- Add-on parts: [MAX98357A pins](https://learn.adafruit.com/adafruit-max98357-i2s-class-d-mono-amp/pinouts),
  [PCF85063A module](https://docs.soldered.com/pcf85063a/overview/), and the QMI8658 module's shop page above

The wiki's table says 8 MB of flash; the rest of their pages say 16 MB, and so does the board this was written with. The
drawings were made with an AI model from those pins (the prompts are in [art/wiring/](art/wiring)) and checked against
the schematic.
