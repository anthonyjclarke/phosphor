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

Phosphor uses none of these, so nothing you connect will show on its pages: they are for your own code, and for the parts
in the next section. Unplug the
power, battery included, before wiring. The colors are the drawing's; the HY2.0 cables that come
with the board (two 4-pin, one 3-pin, two 2-pin) may have others.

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
| Sound chip and speaker   | No radio, beeps or alarm sound         | Amplifier and speaker    |
| Motion sensor            | KNOCK, SHAKE and TILT on the glass     | QMI8658 module           |
| Clock chip               | Wrong time until the network is up     | PCF85063A, coin cell     |
| Battery measurement      | Always shown as full                   | One soldered wire        |
| PWR and BOOT on the back | SCREEN and LIGHT on the glass          | Nothing                  |
| Backlight that dims      | Pixels are darkened instead            | Nothing                  |
| Battery power-off        | Unplug it                              | Switch in the red wire   |
| Microphones              | Nothing: Phosphor has no code for them | Nothing                  |

> [!IMPORTANT]
> **No part has been tried yet.** Phosphor has the code for all four, tested on the board without the parts, and the wiring
> was worked out from the schematic and the makers' documents.

Phosphor looks for the motion sensor, the clock and the battery wire each time it starts, so there is nothing to set. What
it does not find it makes up, as before. The log says what it found:

| Log line                        | Without the part            |
|:--------------------------------|:----------------------------|
| `lcd7: motion sensor on`        | `... not fitted`            |
| `lcd7: clock chip on`           | `... not fitted`            |
| `lcd7: battery 3.92 V`          | `... not measured`          |

Read it with `pio device monitor -e phosphor-lcd7`. The amplifier cannot be detected, so it has no line.

Each part can be fitted on its own, in any order.

### What to buy

![The twelve parts, numbered as in the table](../media/lcd7/add-parts.svg)

| No. | Part                   | Example                              | Price     | Check when buying another      |
|:----|:-----------------------|:-------------------------------------|:----------|:-------------------------------|
| 1   | microSD sniffer        | [SparkFun TOL-09419][sniffer]        | US$13.50  | Brings out all card contacts   |
| 2   | I2S amplifier          | [Adafruit 3006][amp]                 | US$5.95   | MAX98357A, works at 3.3 V      |
| 3   | Speaker                | [Adafruit 3923][speaker]             | US$1.95   | 8 Ω, 1 W or more               |
| 4   | Pin header, 2.54 mm    | Any; comes with the amplifier        | –         | 8 pins for the sniffer         |
| 5   | 5 jumper wires         | Any                                  | –         | Socket to socket, 10 cm        |
| 6   | Motion sensor          | [AnalogLamb CIC QMI8658][qmi]        | US$4.99   | QMI8658, address 0x6B, Qwiic   |
| 7   | Clock                  | [Soldered 333051][rtc]               | £4        | PCF85063A, cell holder, Qwiic  |
| 8   | CR2032 coin cell       | Any                                  | –         | For the clock; not included    |
| 9   | Qwiic cable to sockets | [Adafruit 4397][qsockets]            | US$0.95   | 4 single sockets at one end    |
| 10  | Qwiic cable            | [Adafruit 4399][qwiic]               | US$0.95   | Also sold as STEMMA QT         |
| 11  | HY2.0 cables           | Come with the board                  | –         | One 4-pin, one 3-pin           |
| 12  | Battery                | Any; see [Battery](#battery)         | –         | One 3.7 V cell, PH2.0 plug     |

[sniffer]: https://www.sparkfun.com/products/9419
[amp]: https://www.adafruit.com/product/3006
[speaker]: https://www.adafruit.com/product/3923
[qmi]: https://www.analoglamb.com/products/cic-qmi8658-breakout-six-axis-imu-sensor-breakout
[rtc]: https://thepihut.com/products/real-time-clock-rtc-pcf85063a-breakout
[qsockets]: https://www.adafruit.com/product/4397
[qwiic]: https://www.adafruit.com/product/4399

Prices are from December 2026. For **sound** you need 1 to 5, for the **clock** 7 to 9 and 11, for **motion** 6, 9 and 11,
and 10 if you fit both. The **battery level** needs 11 and 12. Two warnings:

- Take these two chips, the QMI8658 and the PCF85063A: the firmware has the code for them. The common MPU6050 and DS3231
  would each need a driver.
- A normal microSD *breakout* is a socket that takes a card. Here you need the reverse, a board with a card-shaped end. If
  the sniffer is sold out, this [microSD breakout from Elecrow](https://www.elecrow.com/microsd-breakout-board.html) has one
  too. I have not checked its pins, so go by the names printed on it.

Tools: a soldering iron for the pins of the sniffer and the amplifier and for the battery wire, and a multimeter. The clock
and the motion sensor need neither.

### Every wire

![All wires, board on the left, added parts on the right](../media/lcd7/add-wires.svg)

| From the board             | GPIO  | Contact or pin   | To               |
|:---------------------------|:------|:-----------------|:-----------------|
| TF card slot, CMD          | 11    | Contact 3        | Amplifier LRC    |
| TF card slot, CLK          | 12    | Contact 5        | Amplifier BCLK   |
| TF card slot, DAT0         | 13    | Contact 7        | Amplifier DIN    |
| TF card slot, VCC (3.3 V)  | –     | Contact 4        | Amplifier Vin    |
| TF card slot, GND          | –     | Contact 6        | Amplifier GND    |
| I2C header, SCL            | 9     | Pin 1, top       | Clock, sensor    |
| I2C header, SDA            | 8     | Pin 2            | Clock, sensor    |
| I2C header, GND            | –     | Pin 3            | Clock, sensor    |
| I2C header, VCC (3.3 V)    | –     | Pin 4            | Clock, sensor    |
| Sensor AD header, AD       | 6     | Pin 1, top       | TP1 on the board |

> [!WARNING]
> Unplug USB **and** the battery before you connect anything. Go by the names printed on the parts and not by the color of
> a wire. Before you switch on, check with the multimeter that 3.3 V and GND are not joined.

### Sound

![Five wires from the microSD sniffer in the TF card slot to the amplifier, and the speaker](../media/lcd7/add-sound.svg)

An I2S amplifier needs three signals, and the display leaves no pin free. The TF card slot has exactly three, and power as
well, and Phosphor does not use a card. The sniffer goes into the slot like a card and brings its contacts out.

1. Solder the 8-pin header to the sniffer and the 7-pin header to the amplifier.
2. Join them with the five jumper wires as in the drawing. Leave **GAIN** and **SD** open.
3. Screw the speaker's two wires into **+** and **−** of the amplifier. If it has a small plug, cut that off.
4. Push the sniffer into the TF card slot, the way round a card goes in. Leave its own socket empty.
5. Plug in USB, open the radio page, tap a station and set the volume to 30.

- **Neither speaker wire may touch ground.** Both carry the sound.
- **Use an 8 Ω speaker.** At 3.3 V it gets about 0.6 W, enough for a desk. A 4 Ω one draws twice as much from the supply that
  also feeds the processor.
- **Keep the wires short,** 10 cm or so.
- **Louder:** the amplifier gives 1.4 W at 5 V. Take Vin from VCC on the I2C header instead of the sniffer, with that header's
  jumper on **5V**. Only do this with **nothing else** on the header, as the jumper raises its signals to 5 V too.

The other pins that reach a header are worse: GPIO 43 and 44 carry the log and flashing, 15 and 16 end in the RS-485 chip,
and 19 and 20 are only two.

### Motion and clock

![The I2C header, the clock and the motion sensor in one chain of cables, and how the sensor sits](../media/lcd7/add-sensors.svg)

Both modules have two Qwiic sockets, so they form a chain and nothing has to be soldered.

1. Leave the I2C jumper on **3V3**: the motion sensor takes 3.6 V at most.
2. Put the coin cell into the clock, the way round its holder is marked.
3. Plug the board's 4-pin HY2.0 cable into the I2C header.
4. Push its four pins into the sockets of the Qwiic cable, by the header's names: SCL yellow, SDA blue, GND black, VCC red.
   Trace each wire from its pin, as the board's cable may have other colors.
5. Plug the Qwiic end into the clock, and the second Qwiic cable from the clock to the motion sensor. For one module alone,
   plug the first cable straight into it.
6. Fix the motion sensor to the board or its case. On loose wires it feels neither a knock nor the tilt.

The sensor's axes must lie as in the drawing, seen from the front: **X** to the left, **Y** down, **Z** out of the glass. Its
board or data sheet shows them. If tilting moves the picture the wrong way, it sits turned. KNOCK, SHAKE and TILT on the
glass keep working, on top of what it feels.

The clock is set from the network, so let the board go online once after fitting it.

### Battery level

![TP1 on the back of the board wired to the AD pin, with the steps](../media/lcd7/add-battery.svg)

Only useful with a battery. The test point **TP1**, in the middle of the right half of the board, carries a third of the
battery's voltage, 1.4 V when full. That is the same ratio as on the 3.49 board.

1. Plug the 3-pin HY2.0 cable into the Sensor AD header and find the wire of its top pin, **AD**, with the multimeter.
2. Solder the other end of that wire to TP1. Use little heat; it is a bare dot and nothing holds the wire but the solder.
3. Insulate the ends of the other two wires, one of which carries 3.3 V.
4. Connect the battery, **+** and **−** checked, and then start the board: it looks for the wire only then.

There is no signal for charging: Phosphor guesses it from the voltage, as on the 3.49 board, and may take some minutes.
With a real reading its battery saver also works, and dims the picture below 20 %.

### If it does not work

| What you see                   | Check                                        |
|:-------------------------------|:---------------------------------------------|
| No sound, station playing      | Volume; CLK and CMD swapped; sniffer seated  |
| Crackling                      | Short wires; GND; a 128 kbit/s station       |
| Board restarts when loud       | 8 Ω speaker; a stronger USB supply           |
| `clock chip not fitted`        | SCL and SDA swapped; VCC and GND             |
| `motion sensor not fitted`     | The same; its address jumper on 0x6B         |
| No touch since you wired I2C   | Unplug the modules: SCL or SDA is shorted    |
| `battery not measured`         | Battery connected first; AD wire, not GND    |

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
  [sniffer schematic](https://cdn.sparkfun.com/datasheets/Tools/SparkFun_MicroSD_Sniffer_v10.pdf),
  [PCF85063A module](https://docs.soldered.com/pcf85063a/overview/),
  [QMI8658 module schematic](https://xpulabs.github.io/files/schematic/schematic__cic_sen0002_qmi8658_breakout_v10.pdf)

The wiki's table says 8 MB of flash; the rest of their pages say 16 MB, and so does the board this was written with. The
drawings were made with an AI model from those pins (the prompts are in [art/wiring/](art/wiring)) and checked against
the schematic.
