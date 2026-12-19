// The 3.49 board's I2C chips. A motion sensor and a clock chip wired to the I2C header (lcd7/BOARD.md) are used; whatever is
// not there is made up here. Replaces the firmware's hw/i2c_bsp.cpp.

#include "lcd7.h"
#include "../../firmware/src/hw/i2c_bsp.h"

#define ADDR_EXPANDER 0x20
#define ADDR_TOUCH 0x3b
#define ADDR_MOTION 0x6b
#define ADDR_CLOCK 0x51
#define I2C_TIMEOUT_MS 50

// Stands behind the handles the board code gets, which it only ever hands back to I2cMasterBus.
struct Device {
  uint16_t address;
  i2c_master_dev_handle_t real;  // nullptr: made up
};

static uint8_t expander_reg[4] = { 0xff, 0xff, 0x00, 0xff };

I2cMasterBus::I2cMasterBus(int, int, int) {}
I2cMasterBus::~I2cMasterBus() {}
i2c_master_bus_handle_t I2cMasterBus::Get_I2cBusHandle() { return nullptr; }

bool lcd7_i2c_fitted(uint16_t address) { return i2c_master_probe(lcd7_bus(), address, I2C_TIMEOUT_MS) == ESP_OK; }

esp_err_t lcd7_i2c_add_device(i2c_master_bus_handle_t, const i2c_device_config_t *cfg, i2c_master_dev_handle_t *dev)
{
  Device *d = new Device{ cfg->device_address, nullptr };
  *dev = (i2c_master_dev_handle_t)d;
  if (d->address != ADDR_MOTION && d->address != ADDR_CLOCK) return ESP_OK;
  const bool fitted = lcd7_i2c_fitted(d->address);
  // The firmware reports "QMI8658 on" for the made-up one too.
  if (d->address == ADDR_MOTION) Serial.printf("lcd7: motion sensor %s\n", fitted ? "on" : "not fitted");
  if (!fitted) return ESP_OK;
  return i2c_master_bus_add_device(lcd7_bus(), cfg, &d->real);
}

static uint16_t addressOf(i2c_master_dev_handle_t dev) { return ((Device *)dev)->address; }
static i2c_master_dev_handle_t realOf(i2c_master_dev_handle_t dev) { return ((Device *)dev)->real; }

// reg is -1 for none, here and below, as in the firmware's own version.
int I2cMasterBus::i2c_write_buff(i2c_master_dev_handle_t dev, int reg, uint8_t *buf, uint8_t len)
{
  if (realOf(dev)) {
    uint8_t out[16];
    const int head = reg >= 0 ? 1 : 0;
    if (head + len > (int)sizeof(out)) return ESP_ERR_INVALID_SIZE;
    out[0] = (uint8_t)reg;
    memcpy(out + head, buf, len);
    return i2c_master_transmit(realOf(dev), out, head + len, I2C_TIMEOUT_MS);
  }
  if (addressOf(dev) == ADDR_EXPANDER && reg >= 0 && reg < 4 && len) expander_reg[reg] = buf[0];
  return ESP_OK;
}

// The accelerometer (QMI8658), +-2 g, as in the simulator: it points up, against gravity. Standing on the desk the bar
// reads (0, -0.75, 0.62); turning it clockwise swings the in-plane part round. A shake is a 6 Hz swing of more than a g
// for most of a second, a knock a few samples a third stronger. Read from the firmware's motion task. The controls on the
// screen work the same way on the samples of a real sensor.
#define SHAKE_MS 900
static volatile int tilt_deg = 0;
static volatile uint32_t shake_t0 = 0;
static volatile int knock_samples = 0;

void lcd7_set_tilt(int degrees) { tilt_deg = degrees; }
int lcd7_tilt() { return tilt_deg; }
void lcd7_shake() { shake_t0 = millis() | 1; }
void lcd7_knock() { knock_samples = 3; }

static void motionSample(uint8_t *out, const float (&g)[3])
{
  const float a = tilt_deg * DEG_TO_RAD;
  float s[3] = { g[0] * cosf(a) - g[1] * sinf(a), g[0] * sinf(a) + g[1] * cosf(a), g[2] };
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
  if (realOf(dev)) {
    const uint8_t from = (uint8_t)reg;
    const esp_err_t err = reg >= 0 ? i2c_master_transmit_receive(realOf(dev), &from, 1, buf, len, I2C_TIMEOUT_MS)
                                   : i2c_master_receive(realOf(dev), buf, len, I2C_TIMEOUT_MS);
    if (err == ESP_OK && addressOf(dev) == ADDR_MOTION && reg == 0x35 && len >= 6) {
      float g[3];
      for (int i = 0; i < 3; i++) g[i] = (int16_t)(buf[2 * i] | (buf[2 * i + 1] << 8)) / 16384.0f;
      motionSample(buf, g);
    }
    return err;
  }
  memset(buf, 0, len);
  if (addressOf(dev) == ADDR_EXPANDER && reg >= 0 && reg < 4 && len) buf[0] = expander_reg[reg];
  if (addressOf(dev) == ADDR_MOTION && reg == 0x00 && len) buf[0] = 0x05;  // WHO_AM_I
  if (addressOf(dev) == ADDR_MOTION && reg == 0x35 && len >= 6) motionSample(buf, { 0, -0.75f, 0.62f });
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
