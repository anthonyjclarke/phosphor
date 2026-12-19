// The 800x480 RGB panel, its backlight and the CH422G expander they hang on.

#include "lcd7.h"
#include <esp_lcd_panel_rgb.h>
#include <esp_flash.h>
#include <soc/lcd_cam_struct.h>
#include <freertos/semphr.h>

#define PANEL_W 800
#define PANEL_H 480

#define I2C_SDA_PIN 8
#define I2C_SCL_PIN 9

// 14 MHz and not the vendor's 16: with Wi-Fi busy the faster clock starves on PSRAM (found in the Pong Clock project).
#define PCLK_HZ (14 * 1000 * 1000)
// The panel is fed from two small buffers in internal RAM; each time one is out, an interrupt fills it again while the
// other is sent. That leaves BOUNCE_LINES * 59 us, and a fill that ends late shows as a flicker. Reading PSRAM takes half
// of that on average but at times twice as much, when the cache has to write back what was just drawn. So the fills take
// their lines from a reserve in internal RAM, and the interrupt uses up to AHEAD_US of what is left to top it up.
// 330 us was not enough: while pages change it buys 5 lines where 10 are used, and the reserve runs dry.
// (DMA copies, esp_async_memcpy, were tried and are slower than the processor.)
#define BOUNCE_LINES 10
#define AHEAD_LINES 24
#define AHEAD_US 500
#define LINE_PX (PANEL_W + 4 + 8 + 8)
#define FRAME_LINES (PANEL_H + 4 + 16 + 16)

// While flash is erased or written the core blocks all interrupts, the fills' too, for up to 16 ms: every saved setting
// showed as a flicker. So flash waits for the pause between two refreshes, and that one pause is made longer, by as many
// lines as the LCD's 10-bit line counter allows: 30 ms, which the panel bridges with the picture it has.
#define HOLD_LINES 1024
#define HOLD_US 30000
#define ERASE_US 20000          // one 4 KB sector; 16 ms was the longest seen
#define WRITE_US(n) (1000 + (n) / 256 * 700)

// CH422G: two addresses, one byte each. Outputs are EXIO0..7, and all start high:
//   1 touch reset, 2 backlight (on or off, it cannot be dimmed), 3 panel reset, 4 TF card select (high = not selected),
//   5 USB or CAN on GPIO 19 and 20 (high = CAN, so the USB socket carries no data), 6 panel power (high = on)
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
// What is drawn on, in PSRAM: the picture on the panel, the one being drawn, and the controls.
static uint16_t *picture[2] = {};
static uint16_t *below = nullptr;
static uint16_t *ahead = nullptr;  // the reserve: line n is in row n % AHEAD_LINES
static volatile int front = 0;
static volatile bool swap_wanted = false;
static SemaphoreHandle_t swapped = nullptr;

static esp_lcd_panel_io_color_trans_done_cb_t done_cb = nullptr;
static void *done_ctx = nullptr;

static volatile bool hold_wanted = false;
static volatile uint32_t hold_end = 0;  // until when flash may be busy (micros), 0 = not at all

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

// -DLCD7_STATS logs every 5 s: panel refreshes a second (33 at this clock), pictures a second, the longest time one
// picture took to send, and how the buffer fills keep up: the longest fill, the longest from the moment it was due to
// its end, how late one started, how many ended too late, and how many lines were not in the reserve in time.
#ifdef LCD7_STATS
static volatile uint32_t frames = 0, fills = 0, fill_sum = 0, fill_max = 0, start_max = 0, done_max = 0, late = 0, misses = 0;
static volatile uint32_t holds = 0, held_max = 0, pause_max = 0;  // the pause between two refreshes, held for flash or not

static void IRAM_ATTR timeFill(uint32_t t0, int index)
{
  static uint32_t due = 0;
  const uint32_t period = (uint64_t)BOUNCE_LINES * LINE_PX * F_CPU / PCLK_HZ;  // in CPU cycles
  const uint32_t now = esp_cpu_get_cycle_count();
  static uint32_t paused = 0;
  if (index == 0) frames = frames + 1;
  if (index == 1) paused = t0;
  if (index == 2) {
    const bool held = LCD_CAM.lcd_ctrl.lcd_vt_height != FRAME_LINES - 1;
    if (held) holds = holds + 1;
    volatile uint32_t &most = held ? held_max : pause_max;
    if (t0 - paused > most) most = t0 - paused;
  }
  if (index < 2) return;  // made ahead, in the pause between two refreshes
  // From the third on they are due one period apart; one that starts early moves the schedule.
  due += period;
  if (index == 2 || (int32_t)(t0 - due) < 0) due = t0;
  fill_sum = fill_sum + (now - t0) / 240;
  fills = fills + 1;
  if (now - t0 > fill_max) fill_max = now - t0;
  if (t0 - due > start_max) start_max = t0 - due;
  if (now - due > done_max) done_max = now - due;
  if (now - due > period) late = late + 1;
}

static void logStats(uint32_t took_us)
{
  static uint32_t t0 = millis(), f0 = 0, shown = 0, longest = 0;
  shown++;
  longest = max(longest, took_us);
  uint32_t ms = millis() - t0;
  if (ms < 5000) return;
  Serial.printf("lcd7: %.1f refreshes/s, %.1f pictures/s, longest %u us, ", (frames - f0) * 1000.0f / ms, shown * 1000.0f / ms,
                (unsigned)longest);
  Serial.printf("fill %u us (mean %u), start %u us late, done %u us of %u, late %u, misses %u, heap %u\n", (unsigned)fill_max / 240,
                (unsigned)(fill_sum / (fills + 1)), (unsigned)start_max / 240, (unsigned)done_max / 240,
                (unsigned)((uint64_t)BOUNCE_LINES * LINE_PX * 1000000 / PCLK_HZ), (unsigned)late, (unsigned)misses,
                (unsigned)ESP.getFreeHeap());
  Serial.printf("lcd7: held %u times, pause %u us, held %u us\n", (unsigned)holds, (unsigned)pause_max / 240, (unsigned)held_max / 240);
  holds = held_max = pause_max = 0;
  t0 = millis();
  f0 = frames;
  shown = longest = 0;
  fills = fill_sum = fill_max = start_max = done_max = late = misses = 0;
}
#endif

// The lines that are not black count on from the picture (0..171) into the controls; -1 for a black one.
#define USED_LINES (LCD7_STRIP_H + LCD7_BELOW_H)
static inline int IRAM_ATTR usedLine(int y)
{
  if (y >= LCD7_STRIP_Y && y < LCD7_STRIP_Y + LCD7_STRIP_H) return y - LCD7_STRIP_Y;
  if (y >= LCD7_BELOW_Y && y < LCD7_BELOW_Y + LCD7_BELOW_H) return y - LCD7_BELOW_Y + LCD7_STRIP_H;
  return -1;
}

static int next_ahead = 0;  // the first line not yet in the reserve
static int next_out = 0;    // the first line not yet sent

static inline void IRAM_ATTR readAhead()
{
  const uint16_t *src =
    next_ahead < LCD7_STRIP_H ? picture[front] + next_ahead * LCD7_STRIP_W : below + (next_ahead - LCD7_STRIP_H) * LCD7_STRIP_W;
  memcpy(ahead + next_ahead % AHEAD_LINES * LCD7_STRIP_W, src, LCD7_STRIP_W * 2);
  next_ahead = next_ahead + 1;
}

static inline void IRAM_ATTR setFrameLines(int lines)
{
  LCD_CAM.lcd_ctrl.lcd_vt_height = lines - 1;
  LCD_CAM.lcd_user.lcd_update = 1;
}

// Fills one buffer with the panel's lines from pixel pos on, then tops up the reserve. The pictures swap at the top of
// the panel.
static bool IRAM_ATTR onFill(esp_lcd_panel_handle_t, void *buf, int pos, int, void *)
{
  const uint32_t t0 = esp_cpu_get_cycle_count();
  BaseType_t woken = pdFALSE;
  if (pos == 0) {
    if (swap_wanted) {
      front = front ^ 1;
      swap_wanted = false;
      xSemaphoreGiveFromISR(swapped, &woken);
    }
    next_ahead = next_out = 0;
  }
  uint16_t *out = (uint16_t *)buf;
  const int y0 = pos / PANEL_W;
  for (int y = y0; y < y0 + BOUNCE_LINES; y++, out += PANEL_W) {
    const int line = usedLine(y);
    if (line < 0) {
      memset(out, 0, PANEL_W * 2);
      continue;
    }
    while (next_ahead <= line) {  // the reserve has run out
      readAhead();
#ifdef LCD7_STATS
      misses = misses + 1;
#endif
    }
    // Never black first: a line that is late then shows an old picture line, not a black one.
    memset(out, 0, LCD7_STRIP_X * 2);
    memset(out + LCD7_STRIP_X + LCD7_STRIP_W, 0, (PANEL_W - LCD7_STRIP_X - LCD7_STRIP_W) * 2);
    memcpy(out + LCD7_STRIP_X, ahead + line % AHEAD_LINES * LCD7_STRIP_W, LCD7_STRIP_W * 2);
    next_out = line + 1;
  }
#ifdef LCD7_STATS
  timeFill(t0, y0 / BOUNCE_LINES);
#endif
  // The second buffer is filled when the last line of a picture has been sent: the pause begins. The third is the first
  // fill after it.
  if (y0 == BOUNCE_LINES && hold_wanted) {
    hold_wanted = false;
    setFrameLines(HOLD_LINES);
    hold_end = (micros() + HOLD_US) | 1;
  } else if (y0 == 2 * BOUNCE_LINES && hold_end) {
    hold_end = 0;
    setFrameLines(FRAME_LINES);
  }
  const uint32_t budget = AHEAD_US * (uint32_t)(F_CPU / 1000000);
  while (next_ahead < USED_LINES && next_ahead < next_out + AHEAD_LINES && esp_cpu_get_cycle_count() - t0 < budget) readAhead();
  return woken == pdTRUE;
}

// The firmware's battery saver slows the processor to 80 MHz, too slow for the fills, and there is no battery to save.
// The linker sends its calls here (--wrap in platformio.ini).
extern "C" bool __wrap_setCpuFrequencyMhz(uint32_t) { return true; }

// Waits for a pause with need_us left in it. Short writes share one. Gives up after a while, as a flicker is better than
// a setting that is not saved.
static void waitForPause(int need_us)
{
  if (!rgb || xTaskGetSchedulerState() != taskSCHEDULER_RUNNING || xPortInIsrContext()) return;
  for (const uint32_t t0 = millis(); millis() - t0 < 200;) {
    const uint32_t end = hold_end;
    if (end && (int32_t)(end - micros()) > need_us) return;
    hold_wanted = true;
    vTaskDelay(1);
  }
}

// The linker sends the core's calls here, those of the settings and of the file system (--wrap in platformio.ini).
extern "C" esp_err_t __real_esp_flash_erase_region(esp_flash_t *chip, uint32_t start, uint32_t len);
extern "C" esp_err_t __wrap_esp_flash_erase_region(esp_flash_t *chip, uint32_t start, uint32_t len)
{
  esp_err_t err = ESP_OK;
  if (len >= 0x10000 || len % 0x1000) return __real_esp_flash_erase_region(chip, start, len);  // an update, not a setting
  for (uint32_t at = 0; at < len && err == ESP_OK; at += 0x1000) {
    waitForPause(ERASE_US);
    err = __real_esp_flash_erase_region(chip, start + at, 0x1000);
  }
  return err;
}

extern "C" esp_err_t __real_esp_flash_write(esp_flash_t *chip, const void *data, uint32_t address, uint32_t len);
extern "C" esp_err_t __wrap_esp_flash_write(esp_flash_t *chip, const void *data, uint32_t address, uint32_t len)
{
  if (len < 0x1000) waitForPause(WRITE_US(len));  // an update writes whole sectors
  return __real_esp_flash_write(chip, data, address, len);
}

static void beginPanel()
{
  swapped = xSemaphoreCreateBinary();
  for (auto &p : picture) p = (uint16_t *)ps_calloc(LCD7_STRIP_W * LCD7_STRIP_H, 2);
  below = (uint16_t *)ps_calloc(LCD7_STRIP_W * LCD7_BELOW_H, 2);
  ahead = (uint16_t *)heap_caps_malloc(LCD7_STRIP_W * AHEAD_LINES * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!picture[0] || !picture[1] || !below || !ahead) {
    Serial.println("lcd7: out of memory for the picture");
    return;
  }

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
  cfg.bounce_buffer_size_px = PANEL_W * BOUNCE_LINES;
  cfg.hsync_gpio_num = 46;
  cfg.vsync_gpio_num = 3;
  cfg.de_gpio_num = 5;
  cfg.pclk_gpio_num = 7;
  cfg.disp_gpio_num = -1;
  // B3..B7, G2..G7, R3..R7: the panel's lower bits are tied to ground on the board.
  static const int DATA[16] = { 14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40 };
  for (int i = 0; i < 16; i++) cfg.data_gpio_nums[i] = DATA[i];
  cfg.flags.no_fb = 1;
  ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&cfg, &rgb));

  esp_lcd_rgb_panel_event_callbacks_t cbs = {};
  cbs.on_bounce_empty = onFill;
  ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(rgb, &cbs, nullptr));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(rgb));
  ESP_ERROR_CHECK(esp_lcd_panel_init(rgb));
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

// One chunk of portrait rows, turned back to landscape in the hidden picture and dimmed as the backlight cannot be. After
// the last one the two pictures swap, at the top of the next refresh; the next one waits for that.
esp_err_t lcd7_panel_draw(esp_lcd_panel_handle_t, int, int y0, int, int y1, const void *pixels)
{
#ifdef LCD7_STATS
  static uint32_t t0;
  if (y0 == 0) t0 = micros();
#endif
  if (!rgb) return ESP_FAIL;
  if (y0 == 0 && swap_wanted) xSemaphoreTake(swapped, pdMS_TO_TICKS(100));
  uint16_t *back = picture[front ^ 1];
  const bool full = !light || light == FULL_LIGHT;
  const int n = y1 - y0;
  for (int y = 0; y < LCD7_STRIP_H; y++) {
    const uint16_t *src = (const uint16_t *)pixels + (LCD7_STRIP_H - 1 - y);
    uint16_t *dst = back + y * LCD7_STRIP_W + y0;
    for (int i = 0; i < n; i++, src += LCD7_STRIP_H) {
      const uint16_t p = __builtin_bswap16(*src);
      dst[i] = full ? p : lcd7_dim(p);
    }
  }
  if (y1 >= LCD7_STRIP_W) {
    xSemaphoreTake(swapped, 0);
    swap_wanted = true;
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

void lcd7_draw_below(const uint16_t *pixels)
{
  if (below) memcpy(below, pixels, LCD7_STRIP_W * LCD7_BELOW_H * 2);
}

// ---------- pins ----------

void lcd7_pinMode(int, int) {}
int lcd7_digitalRead(int pin) { return lcd7_key(pin); }
void lcd7_digitalWrite(int, int) {}
esp_err_t lcd7_gpio_set_level(gpio_num_t, uint32_t) { return ESP_OK; }
