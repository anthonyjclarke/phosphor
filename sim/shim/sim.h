#pragma once

// The board, as far as the firmware can tell, for the browser build (sim/README.md).
//
// The firmware's own files are compiled unchanged; this header stands in for every SDK header they include (the small
// files next to it only forward here). It declares just what the firmware uses of the Arduino core, FreeRTOS and
// ESP-IDF, with the same names and shapes, and sim/src gives each a browser meaning: the panel is a canvas, the touch
// controller answers with the mouse, NVS is the browser's storage, tasks take turns.

#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

// ---------------------------------------------------------------------------------------------------------- ESP-IDF, C
#ifdef __cplusplus
extern "C" {
#endif

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_NOT_SUPPORTED 0x106
#define ESP_ERR_TIMEOUT 0x107
#define ESP_ERROR_CHECK(x) ((void)(x))
#define ESP_LOGE(tag, ...) ((void)0)
#define ESP_LOGW(tag, ...) ((void)0)
#define ESP_LOGI(tag, ...) ((void)0)
#define ESP_LOGD(tag, ...) ((void)0)

uint32_t esp_random(void);

// Memory: one heap here, whatever kind was asked for.
#define MALLOC_CAP_DMA 1
#define MALLOC_CAP_SPIRAM 2
#define MALLOC_CAP_INTERNAL 4
#define MALLOC_CAP_8BIT 8
#define MALLOC_CAP_DEFAULT 16
void *heap_caps_malloc(size_t size, uint32_t caps);
void *heap_caps_calloc(size_t n, size_t size, uint32_t caps);
void heap_caps_free(void *p);
size_t heap_caps_get_free_size(uint32_t caps);
size_t heap_caps_get_largest_free_block(uint32_t caps);
void *ps_malloc(size_t size);
void *ps_calloc(size_t n, size_t size);
void *ps_realloc(void *p, size_t size);

// FreeRTOS. A tick is a millisecond. Tasks are fibers that take turns whenever one of them waits (sim_rtos.cpp), so
// nothing ever runs at the same moment as anything else.
typedef int BaseType_t;
typedef unsigned int UBaseType_t;
typedef uint32_t TickType_t;
typedef struct SimSemaphore *SemaphoreHandle_t;
typedef struct SimTask *TaskHandle_t;
typedef void (*TaskFunction_t)(void *);
typedef int portMUX_TYPE;
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define pdFAIL 0
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define portTICK_PERIOD_MS 1
SemaphoreHandle_t xSemaphoreCreateMutex(void);
SemaphoreHandle_t xSemaphoreCreateBinary(void);
SemaphoreHandle_t xSemaphoreCreateCounting(UBaseType_t max, UBaseType_t initial);
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t ticks);
BaseType_t xSemaphoreGive(SemaphoreHandle_t s);
BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t s, BaseType_t *woken);
void vSemaphoreDelete(SemaphoreHandle_t s);
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char *name, uint32_t stack, void *arg, UBaseType_t prio,
                                   TaskHandle_t *out, BaseType_t core);
void vTaskDelay(TickType_t ticks);
void vTaskDelayUntil(TickType_t *previous_wake, TickType_t ticks);
void vTaskDelete(TaskHandle_t task);
TickType_t xTaskGetTickCount(void);

// Watchdog and reset reason (core/Watchdog.h).
typedef struct {
  uint32_t timeout_ms;
  uint32_t idle_core_mask;
  bool trigger_panic;
} esp_task_wdt_config_t;
esp_err_t esp_task_wdt_init(const esp_task_wdt_config_t *cfg);
esp_err_t esp_task_wdt_reconfigure(const esp_task_wdt_config_t *cfg);
esp_err_t esp_task_wdt_add(TaskHandle_t task);
esp_err_t esp_task_wdt_reset(void);
typedef enum {
  ESP_RST_UNKNOWN, ESP_RST_POWERON, ESP_RST_EXT, ESP_RST_SW, ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT,
  ESP_RST_WDT, ESP_RST_DEEPSLEEP, ESP_RST_BROWNOUT, ESP_RST_SDIO, ESP_RST_USB
} esp_reset_reason_t;
esp_reset_reason_t esp_reset_reason(void);

// GPIO: BOOT (0) and PWR (16) are the page's buttons; every other pin reads high, which makes this a V1 board.
typedef int gpio_num_t;
esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level);

// Backlight PWM: the duty becomes the brightness of the canvas.
typedef enum { LEDC_LOW_SPEED_MODE } ledc_mode_t;
typedef enum { LEDC_TIMER_0, LEDC_TIMER_1, LEDC_TIMER_2, LEDC_TIMER_3 } ledc_timer_t;
typedef enum { LEDC_CHANNEL_0, LEDC_CHANNEL_1 } ledc_channel_t;
typedef enum { LEDC_TIMER_8_BIT = 8 } ledc_timer_bit_t;
typedef enum { LEDC_USE_RC_FAST_CLK, LEDC_AUTO_CLK } ledc_clk_cfg_t;
typedef enum { LEDC_INTR_DISABLE } ledc_intr_type_t;
typedef struct {
  ledc_mode_t speed_mode;
  ledc_timer_bit_t duty_resolution;
  ledc_timer_t timer_num;
  uint32_t freq_hz;
  ledc_clk_cfg_t clk_cfg;
} ledc_timer_config_t;
typedef struct {
  int gpio_num;
  ledc_mode_t speed_mode;
  ledc_channel_t channel;
  ledc_intr_type_t intr_type;
  ledc_timer_t timer_sel;
  uint32_t duty;
  int hpoint;
} ledc_channel_config_t;
esp_err_t ledc_timer_config(const ledc_timer_config_t *cfg);
esp_err_t ledc_channel_config(const ledc_channel_config_t *cfg);
esp_err_t ledc_set_duty(ledc_mode_t mode, ledc_channel_t channel, uint32_t duty);
esp_err_t ledc_update_duty(ledc_mode_t mode, ledc_channel_t channel);

// I2C: a device is its address. The touch controller (0x3b) and the expander (0x20) answer in sim_board.cpp.
typedef struct SimI2cBus *i2c_master_bus_handle_t;
typedef struct SimI2cDev *i2c_master_dev_handle_t;
typedef enum { I2C_ADDR_BIT_LEN_7 } i2c_addr_bit_len_t;
typedef struct {
  i2c_addr_bit_len_t dev_addr_length;
  uint16_t device_address;
  uint32_t scl_speed_hz;
} i2c_device_config_t;
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t bus, const i2c_device_config_t *cfg, i2c_master_dev_handle_t *out);

// SPI bus and the LCD panel behind it. esp_lcd_panel_draw_bitmap() is where pixels leave the firmware: they arrive
// as the real panel wants them (portrait, high byte first) and are turned back for the canvas.
typedef enum { SPI1_HOST, SPI2_HOST, SPI3_HOST } spi_host_device_t;
#define SPI_DMA_CH_AUTO 3
typedef struct {
  int data0_io_num, data1_io_num, sclk_io_num, data2_io_num, data3_io_num;
  int max_transfer_sz;
} spi_bus_config_t;
esp_err_t spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t *cfg, int dma);

typedef struct SimPanelIo *esp_lcd_panel_io_handle_t;
typedef struct SimPanel *esp_lcd_panel_handle_t;
typedef struct { int unused; } esp_lcd_panel_io_event_data_t;
typedef bool (*esp_lcd_panel_io_color_trans_done_cb_t)(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *data, void *ctx);
typedef struct {
  int cs_gpio_num, dc_gpio_num, spi_mode;
  unsigned int pclk_hz;
  size_t trans_queue_depth;
  esp_lcd_panel_io_color_trans_done_cb_t on_color_trans_done;
  void *user_ctx;
  int lcd_cmd_bits, lcd_param_bits;
  struct {
    unsigned int dc_high_on_cmd : 1, dc_low_on_data : 1, dc_low_on_param : 1, octal_mode : 1, quad_mode : 1,
      sio_mode : 1, lsb_first : 1, cs_high_active : 1;
  } flags;
} esp_lcd_panel_io_spi_config_t;
typedef enum { LCD_RGB_ELEMENT_ORDER_RGB, LCD_RGB_ELEMENT_ORDER_BGR } lcd_rgb_element_order_t;
typedef struct {
  int reset_gpio_num;
  lcd_rgb_element_order_t rgb_ele_order;
  int data_endian;
  unsigned int bits_per_pixel;
  struct { unsigned int reset_active_high : 1; } flags;
  void *vendor_config;
} esp_lcd_panel_dev_config_t;
esp_err_t esp_lcd_new_panel_io_spi(spi_host_device_t bus, const esp_lcd_panel_io_spi_config_t *cfg, esp_lcd_panel_io_handle_t *out);
esp_err_t esp_lcd_panel_init(esp_lcd_panel_handle_t panel);
esp_err_t esp_lcd_panel_reset(esp_lcd_panel_handle_t panel);
esp_err_t esp_lcd_panel_draw_bitmap(esp_lcd_panel_handle_t panel, int x0, int y0, int x1, int y1, const void *pixels);

// Flash partitions: "assets" is the asset pack build.sh puts in the page's files; there is no "ffat" (the settings
// file lives in the browser's storage, LittleFS below).
typedef enum { ESP_PARTITION_TYPE_APP, ESP_PARTITION_TYPE_DATA } esp_partition_type_t;
typedef enum {
  ESP_PARTITION_SUBTYPE_DATA_FAT = 0x81, ESP_PARTITION_SUBTYPE_DATA_SPIFFS = 0x82, ESP_PARTITION_SUBTYPE_ANY = 0xff
} esp_partition_subtype_t;
typedef enum { ESP_PARTITION_MMAP_DATA, ESP_PARTITION_MMAP_INST } esp_partition_mmap_memory_t;
typedef uint32_t esp_partition_mmap_handle_t;
typedef struct {
  void *flash_chip;
  esp_partition_type_t type;
  esp_partition_subtype_t subtype;
  uint32_t address, size, erase_size;
  char label[17];
  bool encrypted, readonly;
} esp_partition_t;
const esp_partition_t *esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype, const char *label);
esp_err_t esp_partition_read(const esp_partition_t *p, size_t offset, void *dst, size_t size);
esp_err_t esp_partition_write(const esp_partition_t *p, size_t offset, const void *src, size_t size);
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t offset, size_t size);
esp_err_t esp_partition_mmap(const esp_partition_t *p, size_t offset, size_t size, esp_partition_mmap_memory_t memory,
                             const void **out, esp_partition_mmap_handle_t *handle);
void esp_partition_munmap(esp_partition_mmap_handle_t handle);

typedef struct {
  const char *base_path, *partition_label;
  const esp_partition_t *partition;
  unsigned int format_if_mount_failed : 1, read_only : 1, dont_mount : 1, grow_on_mount : 1;
} esp_vfs_littlefs_conf_t;
esp_err_t esp_vfs_littlefs_register(const esp_vfs_littlefs_conf_t *conf);
esp_err_t esp_vfs_littlefs_unregister_partition(const esp_partition_t *partition);

// The QR code of the Wi-Fi setup screen, which the simulator never shows (it is always "online").
typedef const uint8_t *esp_qrcode_handle_t;
typedef struct {
  void (*display_func)(esp_qrcode_handle_t qrcode);
  int max_qrcode_version, qrcode_ecc_level;
} esp_qrcode_config_t;
#define ESP_QRCODE_ECC_LOW 0
esp_err_t esp_qrcode_generate(esp_qrcode_config_t *cfg, const char *text);
int esp_qrcode_get_size(esp_qrcode_handle_t qrcode);
bool esp_qrcode_get_module(esp_qrcode_handle_t qrcode, int x, int y);

// Arduino core, the C part.
#define PROGMEM
#define F(s) (s)
#define PI 3.1415926535897932384626433832795
#define HIGH 1
#define LOW 0
#define INPUT 1
#define OUTPUT 3
#define INPUT_PULLUP 5
typedef uint8_t byte;
uint32_t millis(void);
uint32_t micros(void);
void delay(uint32_t ms);
void delayMicroseconds(uint32_t us);
void yield(void);
void pinMode(int pin, int mode);
int digitalRead(int pin);
void digitalWrite(int pin, int level);
bool setCpuFrequencyMhz(uint32_t mhz);
uint32_t getCpuFrequencyMhz(void);
bool getLocalTime(struct tm *out, uint32_t ms);

// The simulator's own side (sim/src), for its replacements of the firmware files that are all hardware.
void sim_reload(void);       // "restart": the page loads again
double sim_now_ms(void);     // the page's clock, in ms
// The wall clock the board would keep: the browser's, shifted to the UTC offset of the city once the weather gave one.
void sim_set_utc_offset(int seconds, bool known);
void sim_wall_time(struct tm *out);

#ifdef __cplusplus
}  // extern "C"
#endif

// -------------------------------------------------------------------------------------------------- Arduino core, C++
#ifdef __cplusplus
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

using std::isnan;
using std::max;
using std::min;

#define constrain(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))
#define radians(deg) ((deg) * 0.017453292519943295)
#define degrees(rad) ((rad) * 57.29577951308232)
inline long map(long x, long in_min, long in_max, long out_min, long out_max)
{
  return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}
inline bool isDigit(int c) { return isdigit(c) != 0; }
inline bool isAlpha(int c) { return isalpha(c) != 0; }
inline bool isAlphaNumeric(int c) { return isalnum(c) != 0; }
inline bool isSpace(int c) { return isspace(c) != 0; }
inline bool isUpperCase(int c) { return isupper(c) != 0; }
inline bool isLowerCase(int c) { return islower(c) != 0; }
long random(long hi);
long random(long lo, long hi);

// The firmware asks the C library for local time; the board's time zone is the city's (see sim_wall_time above).
struct tm *sim_localtime_r(const time_t *t, struct tm *out);
#define localtime_r sim_localtime_r

// Arduino's String, on std::string.
class String {
 public:
  String() {}
  String(const char *s) : s_(s ? s : "") {}
  String(const char *s, size_t n) : s_(s, n) {}
  String(const std::string &s) : s_(s) {}
  String(char c) : s_(1, c) {}
  String(unsigned char v, int base = 10) { fromInt((long long)v, base); }
  String(int v, int base = 10) { fromInt(v, base); }
  String(unsigned int v, int base = 10) { fromInt((long long)v, base); }
  String(long v, int base = 10) { fromInt(v, base); }
  String(unsigned long v, int base = 10) { fromInt((long long)v, base); }
  String(long long v, int base = 10) { fromInt(v, base); }
  String(unsigned long long v, int base = 10) { fromInt((long long)v, base); }
  String(float v, int decimals = 2) { fromFloat(v, decimals); }
  String(double v, int decimals = 2) { fromFloat(v, decimals); }

  const char *c_str() const { return s_.c_str(); }
  unsigned int length() const { return (unsigned int)s_.size(); }
  bool isEmpty() const { return s_.empty(); }
  void reserve(unsigned int n) { s_.reserve(n); }
  const char *begin() const { return s_.c_str(); }
  const char *end() const { return s_.c_str() + s_.size(); }

  char charAt(unsigned int i) const { return i < s_.size() ? s_[i] : 0; }
  char operator[](unsigned int i) const { return charAt(i); }
  char &operator[](unsigned int i)
  {
    static char dummy;
    return i < s_.size() ? s_[i] : (dummy = 0, dummy);
  }
  void setCharAt(unsigned int i, char c)
  {
    if (i < s_.size()) s_[i] = c;
  }

  String &operator+=(const String &o) { return s_ += o.s_, *this; }
  String &operator+=(const char *o) { return s_ += o ? o : "", *this; }
  String &operator+=(char c) { return s_ += c, *this; }
  String &operator+=(int v) { return *this += String(v); }
  String &operator+=(unsigned int v) { return *this += String(v); }
  String &operator+=(long v) { return *this += String(v); }
  String &operator+=(unsigned long v) { return *this += String(v); }
  String &operator+=(float v) { return *this += String(v); }
  String &operator+=(double v) { return *this += String(v); }
  bool concat(const String &o) { return *this += o, true; }
  bool concat(const char *o) { return *this += o, true; }
  bool concat(const char *o, unsigned int n) { return s_.append(o, n), true; }
  bool concat(char c) { return *this += c, true; }

  bool equals(const String &o) const { return s_ == o.s_; }
  bool equals(const char *o) const { return s_ == (o ? o : ""); }
  bool equalsIgnoreCase(const String &o) const { return s_.size() == o.s_.size() && strcasecmp(c_str(), o.c_str()) == 0; }
  int compareTo(const String &o) const { return s_.compare(o.s_); }
  bool operator==(const String &o) const { return s_ == o.s_; }
  bool operator==(const char *o) const { return equals(o); }
  bool operator!=(const String &o) const { return s_ != o.s_; }
  bool operator!=(const char *o) const { return !equals(o); }
  bool operator<(const String &o) const { return s_ < o.s_; }
  bool operator>(const String &o) const { return s_ > o.s_; }
  bool startsWith(const String &p) const { return s_.compare(0, p.s_.size(), p.s_) == 0; }
  bool startsWith(const String &p, unsigned int from) const { return from <= s_.size() && s_.compare(from, p.s_.size(), p.s_) == 0; }
  bool endsWith(const String &p) const
  {
    return p.s_.size() <= s_.size() && s_.compare(s_.size() - p.s_.size(), p.s_.size(), p.s_) == 0;
  }

  int indexOf(char c, unsigned int from = 0) const { return pos(s_.find(c, from)); }
  int indexOf(const String &t, unsigned int from = 0) const { return from > s_.size() ? -1 : pos(s_.find(t.s_, from)); }
  int lastIndexOf(char c) const { return pos(s_.rfind(c)); }
  int lastIndexOf(char c, unsigned int from) const { return pos(s_.rfind(c, from)); }
  int lastIndexOf(const String &t) const { return pos(s_.rfind(t.s_)); }
  String substring(unsigned int from) const { return substring(from, (unsigned int)s_.size()); }
  String substring(unsigned int from, unsigned int to) const
  {
    if (from > to) std::swap(from, to);
    if (from >= s_.size()) return String();
    if (to > s_.size()) to = (unsigned int)s_.size();
    return String(s_.substr(from, to - from));
  }

  void replace(char find, char with)
  {
    for (char &c : s_)
      if (c == find) c = with;
  }
  void replace(const String &find, const String &with)
  {
    if (find.s_.empty()) return;
    for (size_t at = 0; (at = s_.find(find.s_, at)) != std::string::npos; at += with.s_.size()) {
      s_.replace(at, find.s_.size(), with.s_);
    }
  }
  void remove(unsigned int index) { remove(index, (unsigned int)-1); }
  void remove(unsigned int index, unsigned int count)
  {
    if (index < s_.size()) s_.erase(index, count);
  }
  void toLowerCase()
  {
    for (char &c : s_) c = (char)tolower((unsigned char)c);
  }
  void toUpperCase()
  {
    for (char &c : s_) c = (char)toupper((unsigned char)c);
  }
  void trim()
  {
    size_t a = 0, b = s_.size();
    while (a < b && isspace((unsigned char)s_[a])) a++;
    while (b > a && isspace((unsigned char)s_[b - 1])) b--;
    s_ = s_.substr(a, b - a);
  }

  long toInt() const { return atol(c_str()); }
  float toFloat() const { return (float)atof(c_str()); }
  double toDouble() const { return atof(c_str()); }
  explicit operator bool() const { return true; }

 private:
  static int pos(size_t at) { return at == std::string::npos ? -1 : (int)at; }
  void fromInt(long long v, int base);
  void fromFloat(double v, int decimals);
  std::string s_;
};

inline String operator+(const String &a, const String &b) { return String(a) += b; }
inline String operator+(const String &a, const char *b) { return String(a) += b; }
inline String operator+(const char *a, const String &b) { return String(a) += b; }
inline String operator+(const String &a, char b) { return String(a) += b; }
inline String operator+(char a, const String &b) { return String(a) += b; }
inline String operator+(const String &a, int b) { return String(a) += b; }
inline String operator+(const String &a, unsigned int b) { return String(a) += b; }
inline String operator+(const String &a, long b) { return String(a) += b; }
inline String operator+(const String &a, unsigned long b) { return String(a) += b; }
inline String operator+(const String &a, float b) { return String(a) += b; }
inline String operator+(const String &a, double b) { return String(a) += b; }
inline bool operator==(const char *a, const String &b) { return b == a; }
inline bool operator!=(const char *a, const String &b) { return b != a; }

// Print, for U8g2's text output.
class Print {
 public:
  virtual ~Print() {}
  virtual size_t write(uint8_t c) = 0;
  virtual size_t write(const uint8_t *buf, size_t n)
  {
    for (size_t i = 0; i < n; i++) write(buf[i]);
    return n;
  }
  size_t write(const char *s) { return write((const uint8_t *)s, strlen(s)); }
  size_t print(const String &s) { return write((const uint8_t *)s.c_str(), s.length()); }
  size_t print(const char *s) { return write(s); }
  size_t print(char c) { return write((uint8_t)c); }
  size_t print(int v, int base = 10) { return print(String(v, base)); }
  size_t print(unsigned int v, int base = 10) { return print(String(v, base)); }
  size_t print(long v, int base = 10) { return print(String(v, base)); }
  size_t print(unsigned long v, int base = 10) { return print(String(v, base)); }
  size_t print(double v, int decimals = 2) { return print(String(v, decimals)); }
  size_t println() { return write((uint8_t)'\n'); }
  template <typename T> size_t println(const T &v) { return print(v) + println(); }
};

// Serial is the browser's console.
class HardwareSerial {
 public:
  void begin(unsigned long) {}
  void end() {}
  void flush() {}
  int available() { return 0; }
  int read() { return -1; }
  int peek() { return -1; }
  size_t write(uint8_t c) { return fputc(c, stdout), 1; }
  size_t write(const uint8_t *buf, size_t n) { return fwrite(buf, 1, n, stdout); }
  size_t printf(const char *fmt, ...) __attribute__((format(printf, 2, 3)));
  size_t print(const String &s) { return fputs(s.c_str(), stdout), s.length(); }
  size_t print(const char *s) { return fputs(s, stdout), strlen(s); }
  size_t print(char c) { return fputc(c, stdout), 1; }
  size_t print(int v) { return print(String(v)); }
  size_t print(unsigned int v) { return print(String(v)); }
  size_t print(long v) { return print(String(v)); }
  size_t print(unsigned long v) { return print(String(v)); }
  size_t print(double v, int decimals = 2) { return print(String(v, decimals)); }
  size_t println() { return fputc('\n', stdout), 1; }
  template <typename T> size_t println(const T &v) { return print(v) + println(); }
  explicit operator bool() const { return true; }
};
extern HardwareSerial Serial;

class EspClass {
 public:
  uint32_t getFreeHeap() { return 256 * 1024; }
  uint32_t getHeapSize() { return 320 * 1024; }
  uint32_t getMinFreeHeap() { return 200 * 1024; }
  uint32_t getMaxAllocHeap() { return 128 * 1024; }
  uint32_t getFreePsram() { return 6 * 1024 * 1024; }
  uint32_t getPsramSize() { return 8 * 1024 * 1024; }
  uint8_t getChipRevision() { return 2; }
  uint32_t getCpuFreqMHz() { return getCpuFrequencyMhz(); }
  const char *getChipModel() { return "browser"; }
  void restart() { sim_reload(); }
};
extern EspClass ESP;

// Wi-Fi: always connected, as far as the pages can tell.
enum wl_status_t { WL_IDLE_STATUS, WL_NO_SSID_AVAIL, WL_SCAN_COMPLETED, WL_CONNECTED, WL_CONNECT_FAILED, WL_CONNECTION_LOST, WL_DISCONNECTED };
class IPAddress {
 public:
  String toString() const { return "127.0.0.1"; }
};
class WiFiClass {
 public:
  wl_status_t status() { return WL_CONNECTED; }
  IPAddress localIP() { return IPAddress(); }
  String SSID() { return "Simulator"; }
  int RSSI() { return -52; }
  String macAddress() { return "51:4D:00:00:00:00"; }
};
extern WiFiClass WiFi;

// NVS: every key is one entry of the browser's localStorage, so settings, the theme and high scores stay.
class Preferences {
 public:
  bool begin(const char *name, bool read_only = false, const char *partition = nullptr);
  void end() {}
  bool clear();
  bool remove(const char *key);
  bool isKey(const char *key);
  size_t putBool(const char *key, bool v) { return putNumber(key, v); }
  size_t putChar(const char *key, int8_t v) { return putNumber(key, v); }
  size_t putUChar(const char *key, uint8_t v) { return putNumber(key, v); }
  size_t putShort(const char *key, int16_t v) { return putNumber(key, v); }
  size_t putUShort(const char *key, uint16_t v) { return putNumber(key, v); }
  size_t putInt(const char *key, int32_t v) { return putNumber(key, v); }
  size_t putUInt(const char *key, uint32_t v) { return putNumber(key, v); }
  size_t putLong(const char *key, int32_t v) { return putNumber(key, v); }
  size_t putULong(const char *key, uint32_t v) { return putNumber(key, v); }
  size_t putFloat(const char *key, float v) { return putNumber(key, v); }
  size_t putDouble(const char *key, double v) { return putNumber(key, v); }
  size_t putString(const char *key, const char *v);
  size_t putString(const char *key, const String &v) { return putString(key, v.c_str()); }
  bool getBool(const char *key, bool d = false) { return getNumber(key, d) != 0; }
  int8_t getChar(const char *key, int8_t d = 0) { return (int8_t)getNumber(key, d); }
  uint8_t getUChar(const char *key, uint8_t d = 0) { return (uint8_t)getNumber(key, d); }
  int16_t getShort(const char *key, int16_t d = 0) { return (int16_t)getNumber(key, d); }
  uint16_t getUShort(const char *key, uint16_t d = 0) { return (uint16_t)getNumber(key, d); }
  int32_t getInt(const char *key, int32_t d = 0) { return (int32_t)getNumber(key, d); }
  uint32_t getUInt(const char *key, uint32_t d = 0) { return (uint32_t)getNumber(key, d); }
  int32_t getLong(const char *key, int32_t d = 0) { return (int32_t)getNumber(key, d); }
  uint32_t getULong(const char *key, uint32_t d = 0) { return (uint32_t)getNumber(key, d); }
  float getFloat(const char *key, float d = NAN) { return (float)getNumber(key, d); }
  double getDouble(const char *key, double d = NAN) { return getNumber(key, d); }
  String getString(const char *key, const String &d = String());

 private:
  size_t putNumber(const char *key, double v);
  double getNumber(const char *key, double d);
  String ns_;
};

// The settings file system: whole files in localStorage.
namespace fs {
class File {
 public:
  File() {}
  File(const String &path, bool writing, bool exists, const String &body) : path_(path), body_(body), open_(writing || exists), writing_(writing) {}
  explicit operator bool() const { return open_; }
  size_t print(const String &s) { return body_ += s, s.length(); }
  size_t print(const char *s) { return body_ += s, strlen(s); }
  size_t write(const uint8_t *buf, size_t n) { return body_.concat((const char *)buf, n), n; }
  String readString() { return body_; }
  size_t size() const { return body_.length(); }
  void close();

 private:
  String path_, body_;
  bool open_ = false, writing_ = false;
};
class FS {
 public:
  bool begin(bool format_on_fail = false, const char *base = "/littlefs", uint8_t max_open = 10, const char *label = nullptr) { return true; }
  File open(const String &path, const char *mode = "r");
  bool exists(const String &path);
  bool remove(const String &path);
  bool rename(const String &from, const String &to);
};
}  // namespace fs
using fs::File;
extern fs::FS LittleFS;

// HTTP: the browser fetches; the task that asked waits its turns until the answer is there.
#define HTTP_CODE_OK 200
class HTTPClient {
 public:
  ~HTTPClient() { end(); }
  bool begin(const String &url);
  template <typename Client> bool begin(Client &, const String &url) { return begin(url); }
  void setTimeout(uint32_t ms) { timeout_ms_ = ms; }
  void setConnectTimeout(uint32_t) {}
  void setReuse(bool) {}
  void setUserAgent(const String &) {}
  void addHeader(const String &, const String &) {}
  int GET();
  String getString() { return body_; }
  int getSize() { return (int)body_.length(); }
  void end();

 private:
  String url_, body_;
  uint32_t timeout_ms_ = 5000;
  int id_ = -1;
};
#endif  // __cplusplus
