// The firmware's radio and beeps, unchanged, for an I2S amplifier (MAX98357A) on the TF card slot: lcd7/BOARD.md has the
// wiring. The sound chip it sets up, an ES8311, is stood in for in Chips.cpp. Nothing can tell whether an amplifier is
// there, so without one the radio plays all the same, silently. See Board.cpp for how this works.

#include "lcd7.h"
#include <Audio.h>
#include <WiFi.h>

// The card's CLK, CMD and DAT0. The firmware's own pin numbers are picture data and sync lines here.
#define AMP_BCLK_PIN 12
#define AMP_LRC_PIN 11
#define AMP_DIN_PIN 13

#define setPinout(bclk, lrc, dout, mclk) setPinout(AMP_BCLK_PIN, AMP_LRC_PIN, AMP_DIN_PIN, I2S_GPIO_UNUSED)
#define i2c_master_bus_add_device lcd7_i2c_add_device
#define Radio_Begin firmwareRadioBegin

#include "../../firmware/src/boards/touch349/gadget/Radio.cpp"
#undef Radio_Begin

// Wi-Fi stays awake between beacons: its naps make every answer 100 ms late, and with the small TCP window of this core a
// station then arrives more slowly than it plays. They save power, which a board on USB does not need to.
void Radio_Begin(I2cMasterBus *i2c, void (*amp_fn)(bool))
{
  WiFi.setSleep(false);
  firmwareRadioBegin(i2c, amp_fn);
}

// Each time it connects the library wipes 256 KB of PSRAM at once, and the panel cannot read its picture meanwhile: a line
// comes late and the display flickers. So large wipes are made in pieces, with a pause for the panel after each.
extern "C" void *__real_memset(void *dst, int c, size_t n);
extern "C" void *IRAM_ATTR __wrap_memset(void *dst, int c, size_t n)
{
  if (n < 128 * 1024 || xTaskGetSchedulerState() != taskSCHEDULER_RUNNING || xPortInIsrContext()) return __real_memset(dst, c, n);
  for (size_t at = 0; at < n; at += 4096) {
    __real_memset((uint8_t *)dst + at, c, min<size_t>(4096, n - at));
    vTaskDelay(1);
  }
  return dst;
}

// The audio library asks for 16 buffers of 512 frames, and as many for a recording it never makes: 64 KB of the internal
// RAM that Wi-Fi and the panel need. These hold 43 ms, in 16 KB. The linker sends its call here (--wrap in platformio.ini).
extern "C" esp_err_t __real_i2s_new_channel(const i2s_chan_config_t *cfg, i2s_chan_handle_t *tx, i2s_chan_handle_t *rx);
extern "C" esp_err_t __wrap_i2s_new_channel(const i2s_chan_config_t *cfg, i2s_chan_handle_t *tx, i2s_chan_handle_t *rx)
{
  i2s_chan_config_t small = *cfg;
  small.dma_desc_num = 8;
  small.dma_frame_num = 256;
  return __real_i2s_new_channel(&small, tx, rx);
}
