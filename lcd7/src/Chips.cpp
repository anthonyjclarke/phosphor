// The 3.49 board's I2C chips, clock and battery, which this board does not have. Replaces the firmware's
// hw/i2c_bsp.cpp, hw/i2c_equipment.cpp and hw/adc_bsp.cpp.

#include "lcd7.h"
#include "../../firmware/src/hw/i2c_bsp.h"
#include "../../firmware/src/hw/i2c_equipment.h"
#include "../../firmware/src/hw/adc_bsp.h"

// ---------- I2C ----------

#define ADDR_EXPANDER 0x20
#define ADDR_TOUCH 0x3b
#define ADDR_MOTION 0x6b

// Stands behind the handles the board code gets, which it only ever hands back to I2cMasterBus.
struct FakeDevice {
  uint16_t address;
};

static uint8_t expander_reg[4] = { 0xff, 0xff, 0x00, 0xff };

I2cMasterBus::I2cMasterBus(int, int, int) {}
I2cMasterBus::~I2cMasterBus() {}
i2c_master_bus_handle_t I2cMasterBus::Get_I2cBusHandle() { return nullptr; }

esp_err_t lcd7_i2c_add_device(i2c_master_bus_handle_t, const i2c_device_config_t *cfg, i2c_master_dev_handle_t *dev)
{
  *dev = (i2c_master_dev_handle_t) new FakeDevice{ cfg->device_address };
  return ESP_OK;
}

static uint16_t addressOf(i2c_master_dev_handle_t dev) { return ((FakeDevice *)dev)->address; }

int I2cMasterBus::i2c_write_buff(i2c_master_dev_handle_t dev, int reg, uint8_t *buf, uint8_t len)
{
  if (addressOf(dev) == ADDR_EXPANDER && reg >= 0 && reg < 4 && len) expander_reg[reg] = buf[0];
  return ESP_OK;
}

// The accelerometer (QMI8658), +-2 g, as in the simulator: it points up, against gravity. Standing on the desk the bar
// reads (0, -0.75, 0.62); turning it clockwise swings the in-plane part round. A shake is a 6 Hz swing of more than a g
// for most of a second, a knock a few samples a third stronger. Read from the firmware's motion task.
#define SHAKE_MS 900
static volatile int tilt_deg = 0;
static volatile uint32_t shake_t0 = 0;
static volatile int knock_samples = 0;

void lcd7_set_tilt(int degrees) { tilt_deg = degrees; }
int lcd7_tilt() { return tilt_deg; }
void lcd7_shake() { shake_t0 = millis() | 1; }
void lcd7_knock() { knock_samples = 3; }

static void motionSample(uint8_t *out)
{
  const float a = tilt_deg * DEG_TO_RAD;
  float s[3] = { 0.75f * sinf(a), -0.75f * cosf(a), 0.62f };
  const uint32_t shaking = millis() - shake_t0;
  if (shake_t0 && shaking < SHAKE_MS) s[0] += 1.6f * sinf(shaking * TWO_PI * 6 / 1000);
  if (knock_samples > 0) {
    knock_samples = knock_samples - 1;
    for (float &v : s) v *= 1.35f;
  }
  for (int i = 0; i < 3; i++) {
    const int16_t raw = (int16_t)constrain(lroundf(s[i] * 16384.0f), -32768L, 32767L);
    out[2 * i] = raw & 0xff;
    out[2 * i + 1] = (raw >> 8) & 0xff;
  }
}

int I2cMasterBus::i2c_read_buff(i2c_master_dev_handle_t dev, int reg, uint8_t *buf, uint8_t len)
{
  memset(buf, 0, len);
  if (addressOf(dev) == ADDR_EXPANDER && reg >= 0 && reg < 4 && len) buf[0] = expander_reg[reg];
  if (addressOf(dev) == ADDR_MOTION && reg == 0x00 && len) buf[0] = 0x05;  // WHO_AM_I
  if (addressOf(dev) == ADDR_MOTION && reg == 0x35 && len >= 6) motionSample(buf);
  return ESP_OK;
}

// The 3.49 board's touch controller: the number of fingers, then the first one along the long edge and across the short
// one, both mirrored (Touch349Board::readTouch turns them back).
int I2cMasterBus::i2c_master_write_read_dev(i2c_master_dev_handle_t dev, uint8_t *, uint8_t, uint8_t *buf, uint8_t len)
{
  memset(buf, 0, len);
  int x, y;
  if (addressOf(dev) != ADDR_TOUCH || len < 6 || !lcd7_touch(x, y)) return ESP_OK;
  const int along = LCD7_STRIP_W - 1 - x, across = LCD7_STRIP_H - 1 - y;
  buf[1] = 1;
  buf[2] = along >> 8;
  buf[3] = along & 0xff;
  buf[4] = across >> 8;
  buf[5] = across & 0xff;
  return ESP_OK;
}

// ---------- clock ----------

// The firmware keeps local time in the clock chip and sets it from NTP. Here it is a count of seconds that runs on the
// chip's timer, so it starts from the build time after a power cut and is right once the network is up.
static int64_t clock_base_s = 0;  // seconds since 1970, as if the local time were UTC

static int64_t uptimeSeconds() { return esp_timer_get_time() / 1000000; }

static int64_t daysFromCivil(int y, int m, int d)
{
  y -= m <= 2;
  int era = y / 400, yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

void Rtc_Setup(I2cMasterBus *, uint8_t) {}

void Rtc_SetTime(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute, uint8_t second)
{
  clock_base_s = daysFromCivil(year, month, day) * 86400 + hour * 3600 + minute * 60 + second - uptimeSeconds();
}

void Rtc_GetTime(rtcTimeStruct_t *out)
{
  time_t s = (time_t)(clock_base_s + uptimeSeconds());
  struct tm t;
  gmtime_r(&s, &t);
  *out = { t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, t.tm_wday };
}

// ---------- battery ----------

// The board has a battery socket and a charger, but its voltage goes to a test point and not to a pin, so there is nothing
// to read: always full and on the cable.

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
