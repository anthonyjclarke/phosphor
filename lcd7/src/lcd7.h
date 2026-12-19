#pragma once

// Phosphor on the Waveshare ESP32-S3-Touch-LCD-7 (800x480 RGB panel, GT911 touch, CH422G expander).
//
// The board: ESP32-S3 at 240 MHz, 16 MB flash, 8 MB OPI PSRAM, 7" IPS panel without a memory of its own, 5 V 450 mA.
// Connect it by the USB-C socket marked UART1 (a CH343 on UART0), with the UART1 / UART2 switch on UART1. There is no
// speaker, motion sensor or clock chip, and the battery cannot be measured. lcd7/BOARD.md has the wiring diagrams.
//
// Those parts can be added: an I2S amplifier on the TF card pins (Radio.cpp), a QMI8658 (0x6B) and a PCF85063A (0x51) on
// I2C (Chips.cpp, Clock.cpp) and a third of the battery voltage on GPIO 6 (Battery.cpp). Each is looked for at the start,
// but for the amplifier, which cannot be told apart from an empty card slot.
//
// Where every pin goes (schematic V1.2). None is free; GPIO 6 is the only one with nothing attached on the board.
//   panel data  B3..B7 = 14 38 18 17 10, G2..G7 = 39 0 45 48 47 21, R3..R7 = 1 2 42 41 40
//   panel sync  HSYNC 46, VSYNC 3, DE 5, PCLK 7
//   I2C         SDA 8, SCL 9: GT911 (0x5D, INT 4), CH422G (0x24, 0x38) and the I2C header
//   UART0       TX 43, RX 44: the UART1 socket or the UART2 header, by the switch
//   amplifier   BCLK 12, LRC 11, DIN 13: the TF card slot
//   battery     Sensor AD 6, if wired to TP1
//   not used    RS-485 TX 15 RX 16, CAN TX 20 RX 19 (or the USB socket)
// GPIO 0 is also the BOOT button, so that cannot be read while the panel runs.
//
// The firmware's own board code (Touch349Board.cpp) runs here unchanged: Board.cpp compiles it with its hardware calls
// renamed to the lcd7_* functions below, which stand in for the pins, panel and backlight of the 3.49 board. The I2C
// chips are stood in for in Chips.cpp.

#include <Arduino.h>
#include <driver/i2c_master.h>
#include <driver/ledc.h>
#include <driver/spi_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>

// Where the 640x172 picture sits on the 800x480 panel: it and the controls under it are centered together.
#define LCD7_STRIP_W 640
#define LCD7_STRIP_H 172
#define LCD7_STRIP_X ((800 - LCD7_STRIP_W) / 2)
#define LCD7_STRIP_Y 84
#define LCD7_BELOW_Y (LCD7_STRIP_Y + LCD7_STRIP_H + 24)
#define LCD7_BELOW_H 116

// Pins. Most of the 3.49 board's pin numbers are picture data or sync lines on this board, so none may reach the chip.
void lcd7_pinMode(int pin, int mode);
int lcd7_digitalRead(int pin);
void lcd7_digitalWrite(int pin, int level);
esp_err_t lcd7_gpio_set_level(gpio_num_t pin, uint32_t level);

// Panel: the firmware sends 172 wide rows of a 640 tall portrait panel, high byte first.
esp_err_t lcd7_spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t *cfg, spi_dma_chan_t dma);
esp_err_t lcd7_new_panel_io(esp_lcd_spi_bus_handle_t bus, const esp_lcd_panel_io_spi_config_t *cfg, esp_lcd_panel_io_handle_t *io);
esp_err_t lcd7_new_panel(esp_lcd_panel_io_handle_t io, const esp_lcd_panel_dev_config_t *cfg, esp_lcd_panel_handle_t *panel);
esp_err_t lcd7_panel_init(esp_lcd_panel_handle_t panel);
esp_err_t lcd7_panel_draw(esp_lcd_panel_handle_t panel, int x0, int y0, int x1, int y1, const void *pixels);

// Backlight: the 3.49 board's PWM duty (active low, dark from about 165 of 256).
esp_err_t lcd7_ledc_timer_config(const ledc_timer_config_t *cfg);
esp_err_t lcd7_ledc_channel_config(const ledc_channel_config_t *cfg);
esp_err_t lcd7_ledc_set_duty(ledc_mode_t mode, ledc_channel_t channel, uint32_t duty);
esp_err_t lcd7_ledc_update_duty(ledc_mode_t mode, ledc_channel_t channel);

// I2C: the 3.49 board's chips, real where they are wired to the I2C header and made up where not (Chips.cpp).
bool lcd7_i2c_fitted(uint16_t address);
esp_err_t lcd7_i2c_add_device(i2c_master_bus_handle_t bus, const i2c_device_config_t *cfg, i2c_master_dev_handle_t *dev);

// The real I2C bus (SDA 8, SCL 9) with the CH422G and the GT911 on it.
i2c_master_bus_handle_t lcd7_bus();
// An output of the CH422G.
#define LCD7_EXIO_TP_RST 1
bool lcd7_set_exio(int bit, bool on);

// 0 = the backlight is off, else how much of 32 the pixels are lit, as the backlight itself cannot be dimmed.
int lcd7_light();
uint16_t lcd7_dim(uint16_t color);
// Shows the controls, LCD7_BELOW_H rows as wide as the picture.
void lcd7_draw_below(const uint16_t *pixels);

// The PANEL RAW theme is on (Theme.cpp).
bool lcd7_raw();

void lcd7_touch_begin();
// Where a finger is on the picture (0..639, 0..171); false when there is none.
bool lcd7_touch(int &x, int &y);

// Controls.cpp: the buttons and the slider, in panel coordinates. down() is false where there is no control.
bool lcd7_controls_down(int x, int y);
void lcd7_controls_move(int x);
void lcd7_controls_up();
void lcd7_controls_tick();  // redraws them when needed
int lcd7_key(int pin);      // level of the BOOT and PWR pins

// What the motion sensor feels (Chips.cpp).
void lcd7_set_tilt(int degrees);  // clockwise, -180..180
int lcd7_tilt();
void lcd7_shake();
void lcd7_knock();
