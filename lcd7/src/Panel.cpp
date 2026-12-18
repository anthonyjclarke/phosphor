// The 800x480 RGB panel, its backlight and the CH422G expander they hang on.

#include "lcd7.h"
#include <esp_lcd_panel_rgb.h>
#include <freertos/semphr.h>

#define PANEL_W 800
#define PANEL_H 480

#define I2C_SDA_PIN 8
#define I2C_SCL_PIN 9

// 14 MHz and not the vendor's 16: with Wi-Fi busy the faster clock starves on PSRAM (found in the Pong Clock project).
#define PCLK_HZ (14 * 1000 * 1000)
// Lines go out through internal RAM; straight from PSRAM the picture drifts sideways.
#define BOUNCE_LINES 10

// CH422G: two addresses, one byte each. Outputs are EXIO0..7.
#define CH422G_MODE_ADDR 0x24
#define CH422G_OUT_ADDR 0x38
#define EXIO_LCD_BL 2
#define EXIO_LCD_RST 3

#define DUTY_DIMMEST 150  // BL_DUTY_DIMMEST in Touch349Board.cpp: the dimmest level that is still lit
#define DUTY_DARK 165
#define FULL_LIGHT 32
#define LEAST_LIGHT 8     // pixel scale of 32 at the dimmest level

static i2c_master_dev_handle_t ch422g_out = nullptr;
static uint8_t exio = 0xff;

static esp_lcd_panel_handle_t rgb = nullptr;
static uint16_t *fb[2] = {};
static int back = 1;
static SemaphoreHandle_t frame_end = nullptr;

static esp_lcd_panel_io_color_trans_done_cb_t done_cb = nullptr;
static void *done_ctx = nullptr;

static uint32_t duty_next = 256;
static int light = 0;  // 0 = backlight off, else the pixel scale of 32

uint16_t lcd7_dim(uint16_t color)
{
  const uint32_t w = light ? light : FULL_LIGHT;
  if (w == FULL_LIGHT) return color;
  return (uint16_t)((((color & 0xF81F) * w >> 5) & 0xF81F) | (((color & 0x07E0) * w >> 5) & 0x07E0));
}

// ---------- expander ----------

i2c_master_bus_handle_t lcd7_bus()
{
  static i2c_master_bus_handle_t bus = nullptr;
  if (!bus) {
    i2c_master_bus_config_t cfg = {};
    cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    cfg.i2c_port = I2C_NUM_0;
    cfg.sda_io_num = (gpio_num_t)I2C_SDA_PIN;
    cfg.scl_io_num = (gpio_num_t)I2C_SCL_PIN;
    cfg.glitch_ignore_cnt = 7;
    cfg.flags.enable_internal_pullup = true;
    ESP_ERROR_CHECK(i2c_new_master_bus(&cfg, &bus));
  }
  return bus;
}

static i2c_master_dev_handle_t addDevice(uint16_t address)
{
  i2c_device_config_t cfg = {};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.device_address = address;
  cfg.scl_speed_hz = 400000;
  i2c_master_dev_handle_t dev = nullptr;
  ESP_ERROR_CHECK(i2c_master_bus_add_device(lcd7_bus(), &cfg, &dev));
  return dev;
}

bool lcd7_set_exio(int bit, bool on)
{
  exio = on ? exio | (1 << bit) : exio & ~(1 << bit);
  return i2c_master_transmit(ch422g_out, &exio, 1, 100) == ESP_OK;
}

static void beginExpander()
{
  i2c_master_dev_handle_t mode = addDevice(CH422G_MODE_ADDR);
  ch422g_out = addDevice(CH422G_OUT_ADDR);
  uint8_t outputs = 0x01;
  bool ok = i2c_master_transmit(mode, &outputs, 1, 100) == ESP_OK;
  ok &= lcd7_set_exio(EXIO_LCD_BL, false);
  ok &= lcd7_set_exio(EXIO_LCD_RST, false);
  delay(10);
  ok &= lcd7_set_exio(EXIO_LCD_RST, true);
  delay(100);
  Serial.printf("lcd7: CH422G %s\n", ok ? "on" : "not answering");
}

// ---------- panel ----------

// -DLCD7_STATS logs every 5 s: panel refreshes a second (33 at this clock; fewer means the bus starves), pictures a
// second, and the longest time one picture took to send.
#ifdef LCD7_STATS
static volatile uint32_t frames = 0;

static void logStats(uint32_t took_us)
{
  static uint32_t t0 = millis(), f0 = 0, shown = 0, longest = 0;
  shown++;
  longest = max(longest, took_us);
  uint32_t ms = millis() - t0;
  if (ms < 5000) return;
  Serial.printf("lcd7: %.1f refreshes/s, %.1f pictures/s, longest %u us, heap %u, least %u\n", (frames - f0) * 1000.0f / ms,
                shown * 1000.0f / ms, (unsigned)longest, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  t0 = millis();
  f0 = frames;
  shown = longest = 0;
}
#endif

static bool IRAM_ATTR onFrameEnd(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t *, void *)
{
#ifdef LCD7_STATS
  frames = frames + 1;
#endif
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(frame_end, &woken);
  return woken == pdTRUE;
}

static void beginPanel()
{
  frame_end = xSemaphoreCreateBinary();

  esp_lcd_rgb_panel_config_t cfg = {};
  cfg.clk_src = LCD_CLK_SRC_DEFAULT;
  cfg.timings.pclk_hz = PCLK_HZ;
  cfg.timings.h_res = PANEL_W;
  cfg.timings.v_res = PANEL_H;
  cfg.timings.hsync_pulse_width = 4;
  cfg.timings.hsync_back_porch = 8;
  cfg.timings.hsync_front_porch = 8;
  cfg.timings.vsync_pulse_width = 4;
  cfg.timings.vsync_back_porch = 16;
  cfg.timings.vsync_front_porch = 16;
  cfg.timings.flags.pclk_active_neg = 1;
  cfg.data_width = 16;
  cfg.bits_per_pixel = 16;
  cfg.num_fbs = 2;
  cfg.bounce_buffer_size_px = PANEL_W * BOUNCE_LINES;
  cfg.hsync_gpio_num = 46;
  cfg.vsync_gpio_num = 3;
  cfg.de_gpio_num = 5;
  cfg.pclk_gpio_num = 7;
  cfg.disp_gpio_num = -1;
  static const int DATA[16] = { 14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40 };
  for (int i = 0; i < 16; i++) cfg.data_gpio_nums[i] = DATA[i];
  cfg.flags.fb_in_psram = 1;
  ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&cfg, &rgb));

  esp_lcd_rgb_panel_event_callbacks_t cbs = {};
  cbs.on_frame_buf_complete = onFrameEnd;
  ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(rgb, &cbs, nullptr));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(rgb));
  ESP_ERROR_CHECK(esp_lcd_panel_init(rgb));
  ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(rgb, 2, (void **)&fb[0], (void **)&fb[1]));
  memset(fb[0], 0, PANEL_W * PANEL_H * 2);
  memset(fb[1], 0, PANEL_W * PANEL_H * 2);
  Serial.printf("lcd7: panel on, %d MHz, free heap %u\n", PCLK_HZ / 1000000, (unsigned)ESP.getFreeHeap());
}

esp_err_t lcd7_spi_bus_initialize(spi_host_device_t, const spi_bus_config_t *, spi_dma_chan_t) { return ESP_OK; }

esp_err_t lcd7_new_panel_io(esp_lcd_spi_bus_handle_t, const esp_lcd_panel_io_spi_config_t *cfg, esp_lcd_panel_io_handle_t *io)
{
  done_cb = cfg->on_color_trans_done;
  done_ctx = cfg->user_ctx;
  *io = nullptr;
  return ESP_OK;
}

esp_err_t lcd7_new_panel(esp_lcd_panel_io_handle_t, const esp_lcd_panel_dev_config_t *, esp_lcd_panel_handle_t *panel)
{
  beginExpander();
  beginPanel();
  lcd7_touch_begin();
  *panel = rgb;
  return ESP_OK;
}

esp_err_t lcd7_panel_init(esp_lcd_panel_handle_t) { return ESP_OK; }  // runs in lcd7_new_panel

// One chunk of portrait rows, turned back to landscape in the hidden frame buffer and dimmed as the backlight cannot be.
// After the last one the two buffers swap. The swap shows at the end of the running frame; only then is the other
// buffer free, so the next picture waits for that.
esp_err_t lcd7_panel_draw(esp_lcd_panel_handle_t, int, int y0, int, int y1, const void *pixels)
{
#ifdef LCD7_STATS
  static uint32_t t0;
  if (y0 == 0) t0 = micros();
#endif
  if (y0 == 0) xSemaphoreTake(frame_end, pdMS_TO_TICKS(100));
  const bool full = !light || light == FULL_LIGHT;
  const int n = y1 - y0;
  for (int y = 0; y < LCD7_STRIP_H; y++) {
    const uint16_t *src = (const uint16_t *)pixels + (LCD7_STRIP_H - 1 - y);
    uint16_t *dst = fb[back] + (LCD7_STRIP_Y + y) * PANEL_W + LCD7_STRIP_X + y0;
    for (int i = 0; i < n; i++, src += LCD7_STRIP_H) {
      const uint16_t p = __builtin_bswap16(*src);
      dst[i] = full ? p : lcd7_dim(p);
    }
  }
  if (y1 >= LCD7_STRIP_W) {
    esp_lcd_panel_draw_bitmap(rgb, 0, 0, PANEL_W, PANEL_H, fb[back]);
    back ^= 1;
    xSemaphoreTake(frame_end, 0);  // an end that came before the swap does not count
#ifdef LCD7_STATS
    logStats(micros() - t0);
#endif
  }
  if (done_cb) done_cb(nullptr, nullptr, done_ctx);  // the firmware waits for "chunk sent"
  return ESP_OK;
}

// ---------- backlight ----------

// On or off is the expander's; the levels between are the pixels', so a new level shows with the next picture (the
// firmware draws at least once a second).

esp_err_t lcd7_ledc_timer_config(const ledc_timer_config_t *) { return ESP_OK; }

esp_err_t lcd7_ledc_channel_config(const ledc_channel_config_t *cfg)
{
  duty_next = cfg->duty;
  return lcd7_ledc_update_duty(cfg->speed_mode, cfg->channel);
}

esp_err_t lcd7_ledc_set_duty(ledc_mode_t, ledc_channel_t, uint32_t duty)
{
  duty_next = duty;
  return ESP_OK;
}

esp_err_t lcd7_ledc_update_duty(ledc_mode_t, ledc_channel_t)
{
  int next = 0;
  if (duty_next < DUTY_DARK) {
    next = FULL_LIGHT - (FULL_LIGHT - LEAST_LIGHT) * (int)min<uint32_t>(duty_next, DUTY_DIMMEST) / DUTY_DIMMEST;
  }
  if (next == light) return ESP_OK;
  bool switched = !next != !light;
  light = next;
  if (switched) lcd7_set_exio(EXIO_LCD_BL, light > 0);
  return ESP_OK;
}

int lcd7_light() { return light; }

// Into both buffers: what lies beside the picture does not change with every swap.
void lcd7_draw_below(const uint16_t *pixels, int x, int y, int w, int h)
{
  for (uint16_t *buf : fb) {
    for (int i = 0; i < h; i++) memcpy(buf + (y + i) * PANEL_W + x, pixels + i * w, w * 2);
  }
}

// ---------- pins ----------

void lcd7_pinMode(int, int) {}
int lcd7_digitalRead(int pin) { return lcd7_key(pin); }
void lcd7_digitalWrite(int, int) {}
esp_err_t lcd7_gpio_set_level(gpio_num_t, uint32_t) { return ESP_OK; }
