// The firmware's board class, unchanged, with its hardware calls pointed at lcd7.h. The headers come first, so that the
// new names reach only the code of Touch349Board.cpp and not the SDK's declarations.

#include "lcd7.h"
#include <Preferences.h>
#include <driver/gpio.h>
#include <esp_lcd_io_spi.h>
#include "../../firmware/src/boards/touch349/Touch349Board.h"
#include "../../firmware/src/boards/touch349/gadget/Apps.h"
#include "../../firmware/src/boards/touch349/ExternLib/axs15231b/esp_lcd_axs15231b.h"
#include "../../firmware/src/core/net.h"
#include "../../firmware/src/hw/adc_bsp.h"
#include "../../firmware/src/hw/i2c_equipment.h"

#define pinMode lcd7_pinMode
#define digitalRead lcd7_digitalRead
#define digitalWrite lcd7_digitalWrite
#define gpio_set_level lcd7_gpio_set_level
#define spi_bus_initialize lcd7_spi_bus_initialize
#define esp_lcd_new_panel_io_spi lcd7_new_panel_io
#define esp_lcd_new_panel_axs15231b lcd7_new_panel
#define esp_lcd_panel_init lcd7_panel_init
#define esp_lcd_panel_draw_bitmap lcd7_panel_draw
#define ledc_timer_config lcd7_ledc_timer_config
#define ledc_channel_config lcd7_ledc_channel_config
#define ledc_set_duty lcd7_ledc_set_duty
#define ledc_update_duty lcd7_ledc_update_duty
#define i2c_master_bus_add_device lcd7_i2c_add_device

#include "../../firmware/src/boards/touch349/Touch349Board.cpp"
