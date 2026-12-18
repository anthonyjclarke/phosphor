// The board's hardware in a browser (see sim/shim/sim.h): panel, backlight, touch, buttons, motion sensor, clock,
// battery, the asset partition.
//
// Touch349Board.cpp and Motion.cpp are the firmware's own files and talk to chips; the chips answer here. So what
// the page sends is what a chip would report (a touch reply, accelerometer samples, a button pin level), and the
// firmware's own gesture, knock and button code does the rest.

#include <emscripten.h>
#include "sim.h"
#include "../../firmware/src/hw/adc_bsp.h"
#include "../../firmware/src/hw/i2c_equipment.h"

#define PANEL_W 640  // landscape, as the page shows it
#define PANEL_H 172

// ---------------------------------------------------------------------------------------------- input from the page
static bool touch_down = false, touch_unread = false, touch_release_pending = false;
static int touch_x = 0, touch_y = 0;
static bool boot_down = false, pwr_down = false;
static float tilt_deg = 0;
static double shake_until_ms = 0;
static int knock_samples = 0;

extern "C" {

// A finger on the glass, in landscape pixels. A press shorter than one poll of the touch controller is held until it
// has been read once, so a quick click is still a tap.
EMSCRIPTEN_KEEPALIVE void sim_touch(int down, int x, int y)
{
  if (down) {
    touch_x = constrain(x, 0, PANEL_W - 1);
    touch_y = constrain(y, 0, PANEL_H - 1);
    if (!touch_down) touch_unread = true;
    touch_down = true;
    touch_release_pending = false;
  } else if (touch_unread) {
    touch_release_pending = true;
  } else {
    touch_down = false;
  }
}

EMSCRIPTEN_KEEPALIVE void sim_button(int pwr, int down)
{
  (pwr ? pwr_down : boot_down) = down != 0;
}

// The bar turned clockwise by this many degrees, as seen from the front.
EMSCRIPTEN_KEEPALIVE void sim_tilt(float degrees) { tilt_deg = degrees; }
EMSCRIPTEN_KEEPALIVE void sim_shake(void) { shake_until_ms = sim_now_ms() + 900; }
EMSCRIPTEN_KEEPALIVE void sim_knock(void) { knock_samples = 3; }

}  // extern "C"

// ------------------------------------------------------------------------------------------------------------ pins
#define PIN_BOOT 0
#define PIN_PWR 16

void pinMode(int, int) {}
void digitalWrite(int, int) {}
esp_err_t gpio_set_level(gpio_num_t, uint32_t) { return ESP_OK; }

// Buttons are low while pressed. GPIO 21 stays high: no frame pulses there, so the firmware takes this for a V1 board.
int digitalRead(int pin)
{
  if (pin == PIN_BOOT) return boot_down ? LOW : HIGH;
  if (pin == PIN_PWR) return pwr_down ? LOW : HIGH;
  return HIGH;
}

// -------------------------------------------------------------------------------------------------------- backlight
EM_JS(void, js_backlight, (double level), { if (Module.simBacklight) Module.simBacklight(level); });

esp_err_t ledc_timer_config(const ledc_timer_config_t *) { return ESP_OK; }
esp_err_t ledc_update_duty(ledc_mode_t, ledc_channel_t) { return ESP_OK; }

// Active low, and the LED driver is dark from a duty of about 165 of 256 (Touch349Board::setDuty).
esp_err_t ledc_set_duty(ledc_mode_t, ledc_channel_t, uint32_t duty)
{
  double level = 1.0 - duty / 165.0;
  js_backlight(level < 0 ? 0 : level);
  return ESP_OK;
}

esp_err_t ledc_channel_config(const ledc_channel_config_t *cfg)
{
  return ledc_set_duty(cfg->speed_mode, cfg->channel, cfg->duty);
}

// ------------------------------------------------------------------------------------------------------------ panel
struct SimPanelIo {
  esp_lcd_panel_io_color_trans_done_cb_t done;
  void *ctx;
};
struct SimPanel {
  SimPanelIo *io;
};

static uint8_t *rgba = nullptr;  // what the glass shows, landscape, for the page's canvas

EM_JS(void, js_present, (const uint8_t *pixels, int w, int h), {
  if (Module.simPresent) Module.simPresent(HEAPU8.subarray(pixels, pixels + w * h * 4), w, h);
});

esp_err_t spi_bus_initialize(spi_host_device_t, const spi_bus_config_t *, int) { return ESP_OK; }

esp_err_t esp_lcd_new_panel_io_spi(spi_host_device_t, const esp_lcd_panel_io_spi_config_t *cfg, esp_lcd_panel_io_handle_t *out)
{
  *out = new SimPanelIo{ cfg->on_color_trans_done, cfg->user_ctx };
  return ESP_OK;
}

extern "C" esp_err_t esp_lcd_new_panel_axs15231b(const esp_lcd_panel_io_handle_t io, const esp_lcd_panel_dev_config_t *, esp_lcd_panel_handle_t *out)
{
  *out = new SimPanel{ io };
  rgba = (uint8_t *)calloc(PANEL_W * PANEL_H, 4);
  return ESP_OK;
}

esp_err_t esp_lcd_panel_init(esp_lcd_panel_handle_t) { return ESP_OK; }
esp_err_t esp_lcd_panel_reset(esp_lcd_panel_handle_t) { return ESP_OK; }

// The panel is portrait, 172 wide and 640 tall, and takes each pixel high byte first. Native (nx, ny) is landscape
// (ny, 171 - nx): the reverse of Touch349Board::push(). The picture goes to the page once its last rows are in.
esp_err_t esp_lcd_panel_draw_bitmap(esp_lcd_panel_handle_t panel, int x0, int y0, int x1, int y1, const void *pixels)
{
  const uint16_t *src = (const uint16_t *)pixels;
  for (int ny = y0; ny < y1; ny++) {
    for (int nx = x0; nx < x1; nx++) {
      uint16_t px = __builtin_bswap16(*src++);
      int lx = ny, ly = PANEL_H - 1 - nx;
      if (lx < 0 || lx >= PANEL_W || ly < 0 || ly >= PANEL_H) continue;
      uint8_t *out = rgba + (ly * PANEL_W + lx) * 4;
      int r = px >> 11, g = (px >> 5) & 0x3f, b = px & 0x1f;
      out[0] = (uint8_t)((r << 3) | (r >> 2));
      out[1] = (uint8_t)((g << 2) | (g >> 4));
      out[2] = (uint8_t)((b << 3) | (b >> 2));
      out[3] = 255;
    }
  }
  if (y1 >= PANEL_W) js_present(rgba, PANEL_W, PANEL_H);
  if (panel->io->done) panel->io->done(panel->io, nullptr, panel->io->ctx);  // "transfer done", at once
  return ESP_OK;
}

// -------------------------------------------------------------------------------------------------------------- I2C
#define ADDR_EXPANDER 0x20
#define ADDR_TOUCH 0x3b
#define ADDR_MOTION 0x6b

struct SimI2cBus {
  int port;
};
struct SimI2cDev {
  uint16_t address;
};

static uint8_t expander_reg[4] = { 0xff, 0xff, 0x00, 0xff };

I2cMasterBus::I2cMasterBus(int, int, int i2c_port) { user_i2c_handle = new SimI2cBus{ i2c_port }; }
I2cMasterBus::~I2cMasterBus() {}
i2c_master_bus_handle_t I2cMasterBus::Get_I2cBusHandle() { return user_i2c_handle; }

esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t, const i2c_device_config_t *cfg, i2c_master_dev_handle_t *out)
{
  *out = new SimI2cDev{ cfg->device_address };
  return ESP_OK;
}

int I2cMasterBus::i2c_write_buff(i2c_master_dev_handle_t dev, int reg, uint8_t *buf, uint8_t len)
{
  if (dev->address == ADDR_EXPANDER && reg >= 0 && reg < 4 && len) expander_reg[reg] = buf[0];
  return ESP_OK;
}

// The accelerometer (QMI8658), +-2 g: it points up, against gravity. Standing on the desk the board reads
// (0, -0.75, 0.62); turning the bar clockwise swings the in-plane part round. A shake is a 6 Hz swing of more than
// a g for most of a second, a knock a few samples a third stronger.
static void motionSample(uint8_t *out)
{
  const float a = tilt_deg * (float)PI / 180.0f;
  float s[3] = { 0.75f * sinf(a), -0.75f * cosf(a), 0.62f };
  double now = sim_now_ms();
  if (now < shake_until_ms) s[0] += 1.6f * sinf((float)(now * 2 * PI * 6 / 1000.0));
  if (knock_samples > 0) {
    knock_samples--;
    for (float &v : s) v *= 1.35f;
  }
  for (int i = 0; i < 3; i++) {
    int16_t raw = (int16_t)constrain(lroundf(s[i] * 16384.0f), -32768, 32767);
    out[2 * i] = (uint8_t)(raw & 0xff);
    out[2 * i + 1] = (uint8_t)((raw >> 8) & 0xff);
  }
}

int I2cMasterBus::i2c_read_buff(i2c_master_dev_handle_t dev, int reg, uint8_t *buf, uint8_t len)
{
  memset(buf, 0, len);
  if (dev->address == ADDR_EXPANDER && reg >= 0 && reg < 4 && len) {
    buf[0] = expander_reg[reg];
  } else if (dev->address == ADDR_MOTION && reg == 0x00 && len) {
    buf[0] = 0x05;  // WHO_AM_I
  } else if (dev->address == ADDR_MOTION && reg == 0x35 && len >= 6) {
    motionSample(buf);
  }
  return ESP_OK;
}

// The touch controller's answer to its read command: the number of fingers, then the first finger along the long
// edge and across the short one, both mirrored against the landscape strip (Touch349Board::readTouch).
int I2cMasterBus::i2c_master_write_read_dev(i2c_master_dev_handle_t dev, uint8_t *, uint8_t, uint8_t *buf, uint8_t len)
{
  memset(buf, 0, len);
  if (dev->address != ADDR_TOUCH || len < 6) return ESP_OK;
  if (touch_down) {
    int along = PANEL_W - 1 - touch_x, across = PANEL_H - 1 - touch_y;
    buf[1] = 1;
    buf[2] = (uint8_t)(along >> 8);
    buf[3] = (uint8_t)(along & 0xff);
    buf[4] = (uint8_t)(across >> 8);
    buf[5] = (uint8_t)(across & 0xff);
  }
  touch_unread = false;
  if (touch_release_pending) {
    touch_release_pending = false;
    touch_down = false;
  }
  return ESP_OK;
}

// ------------------------------------------------------------------------------------------- clock chip and battery
// The clock is the computer's, so there is nothing to set.
void Rtc_Setup(I2cMasterBus *, uint8_t) {}
void Rtc_SetTime(uint16_t, uint8_t, uint8_t, uint8_t, uint8_t, uint8_t) {}

void Rtc_GetTime(rtcTimeStruct_t *t)
{
  struct tm now;
  sim_wall_time(&now);
  t->year = now.tm_year + 1900;
  t->month = now.tm_mon + 1;
  t->day = now.tm_mday;
  t->hour = now.tm_hour;
  t->minute = now.tm_min;
  t->second = now.tm_sec;
  t->week = now.tm_wday;
}

// On the cable, battery full.
void Adc_PortInit(float) {}
void Adc_Update(void) {}
float Adc_GetBatteryVoltage(int *data)
{
  if (data) *data = 0;
  return 4.18f;
}
float Adc_GetSmoothedVoltage(void) { return 4.18f; }
uint8_t Adc_GetBatteryLevel(void) { return 100; }
bool Adc_IsCharging(void) { return true; }

// ------------------------------------------------------------------------------------------------- flash partitions
// The asset pack is a file next to the program (sim/build.sh packs it the way build.sh does for the board).
static esp_partition_t assets_part = {};
static uint8_t *assets_data = nullptr;

const esp_partition_t *esp_partition_find_first(esp_partition_type_t, esp_partition_subtype_t, const char *label)
{
  if (!label || strcmp(label, "assets")) return nullptr;
  if (!assets_data) {
    FILE *f = fopen("/assets.bin", "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    assets_data = (uint8_t *)malloc(size);
    if (fread(assets_data, 1, size, f) != (size_t)size) size = 0;
    fclose(f);
    assets_part.type = ESP_PARTITION_TYPE_DATA;
    assets_part.size = (uint32_t)size;
    assets_part.erase_size = 4096;
    strcpy(assets_part.label, "assets");
    assets_part.readonly = true;
  }
  return &assets_part;
}

esp_err_t esp_partition_read(const esp_partition_t *p, size_t offset, void *dst, size_t size)
{
  if (p != &assets_part || offset + size > p->size) return ESP_ERR_INVALID_ARG;
  memcpy(dst, assets_data + offset, size);
  return ESP_OK;
}

esp_err_t esp_partition_mmap(const esp_partition_t *p, size_t offset, size_t size, esp_partition_mmap_memory_t, const void **out,
                             esp_partition_mmap_handle_t *handle)
{
  if (p != &assets_part || offset + size > p->size) return ESP_ERR_INVALID_ARG;
  *out = assets_data + offset;
  if (handle) *handle = 1;
  return ESP_OK;
}

void esp_partition_munmap(esp_partition_mmap_handle_t) {}
esp_err_t esp_partition_write(const esp_partition_t *, size_t, const void *, size_t) { return ESP_ERR_NOT_SUPPORTED; }
esp_err_t esp_partition_erase_range(const esp_partition_t *, size_t, size_t) { return ESP_ERR_NOT_SUPPORTED; }
esp_err_t esp_vfs_littlefs_register(const esp_vfs_littlefs_conf_t *) { return ESP_ERR_NOT_FOUND; }
esp_err_t esp_vfs_littlefs_unregister_partition(const esp_partition_t *) { return ESP_OK; }

// The Wi-Fi setup screen, with its QR code, never comes up here.
esp_err_t esp_qrcode_generate(esp_qrcode_config_t *, const char *) { return ESP_ERR_NOT_SUPPORTED; }
int esp_qrcode_get_size(esp_qrcode_handle_t) { return 0; }
bool esp_qrcode_get_module(esp_qrcode_handle_t, int, int) { return false; }
