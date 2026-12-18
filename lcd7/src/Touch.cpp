// GT911 touch controller. The firmware asks for touches the way the 3.49 board's chip answers them (Chips.cpp); here is
// where the finger is, in the picture's coordinates.

#include "lcd7.h"

#define GT911_ADDR 0x5D
#define GT911_INT_PIN 4
#define REG_PRODUCT_ID 0x8140
#define REG_STATUS 0x814E  // bit 7: new data, low bits: number of fingers; write 0 to ask for the next
#define REG_POINT1 0x8150  // x low, x high, y low, y high

#define I2C_TIMEOUT_MS 20
// While a finger rests on the glass the chip keeps reporting; silence this long means the lift got lost.
#define LOST_LIFT_MS 300

static i2c_master_dev_handle_t gt911 = nullptr;

static bool readRegs(uint16_t reg, uint8_t *buf, size_t len)
{
  const uint8_t addr[2] = { (uint8_t)(reg >> 8), (uint8_t)reg };
  return i2c_master_transmit_receive(gt911, addr, 2, buf, len, I2C_TIMEOUT_MS) == ESP_OK;
}

void lcd7_touch_begin()
{
  // The chip takes its address from the INT pin as its reset ends: low means 0x5D.
  pinMode(GT911_INT_PIN, OUTPUT);
  digitalWrite(GT911_INT_PIN, LOW);
  delay(10);
  lcd7_set_exio(LCD7_EXIO_TP_RST, false);
  delay(100);
  lcd7_set_exio(LCD7_EXIO_TP_RST, true);
  delay(200);
  pinMode(GT911_INT_PIN, INPUT);

  i2c_device_config_t cfg = {};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.device_address = GT911_ADDR;
  cfg.scl_speed_hz = 400000;
  ESP_ERROR_CHECK(i2c_master_bus_add_device(lcd7_bus(), &cfg, &gt911));
  char id[5] = "";
  if (readRegs(REG_PRODUCT_ID, (uint8_t *)id, 4)) {
    Serial.printf("lcd7: touch GT%s on\n", id);
  } else {
    Serial.println("lcd7: touch not answering (a power cycle may help)");
  }
}

// The finger on the 800x480 glass; false when there is none.
static bool readPanel(int &x, int &y)
{
  static bool down = false;
  static int last_x = 0, last_y = 0;
  static uint32_t last_ms = 0;
  uint8_t status = 0;
  if (gt911 && readRegs(REG_STATUS, &status, 1) && (status & 0x80)) {
    uint8_t p[4];
    if (!(status & 0x0f)) {
      down = false;
    } else if (readRegs(REG_POINT1, p, 4)) {
      last_x = p[0] | (p[1] << 8);
      last_y = p[2] | (p[3] << 8);
      last_ms = millis();
      down = true;
    }
    const uint8_t next[3] = { REG_STATUS >> 8, REG_STATUS & 0xff, 0 };
    i2c_master_transmit(gt911, next, 3, I2C_TIMEOUT_MS);
  } else if (down && millis() - last_ms > LOST_LIFT_MS) {
    down = false;
  }
  x = last_x;
  y = last_y;
  return down;
}

// A touch belongs to what it starts on, the picture or a control, until the finger lifts, wherever it slides. With the
// screen off there is nothing to aim at, so any touch goes to the firmware, which only wakes up on it.
bool lcd7_touch(int &x, int &y)
{
  static bool was_down = false, picture = false, control = false;
  const bool down = readPanel(x, y);
  const int px = x, py = y;
  x -= LCD7_STRIP_X;
  y -= LCD7_STRIP_Y;
  if (down && !was_down) {
    picture = !lcd7_light() || (x >= 0 && x < LCD7_STRIP_W && y >= 0 && y < LCD7_STRIP_H);
    control = !picture && lcd7_controls_down(px, py);
#ifdef LCD7_STATS
    Serial.printf("lcd7: touch %d,%d on %s\n", px, py, picture ? "the picture" : control ? "a control" : "nothing");
#endif
  } else if (down && control) {
    lcd7_controls_move(px);
  } else if (!down && was_down) {
    if (control) lcd7_controls_up();
#ifdef LCD7_STATS
    Serial.printf("lcd7: lift %d,%d\n", px, py);
#endif
  }
  was_down = down;
  lcd7_controls_tick();
  x = constrain(x, 0, LCD7_STRIP_W - 1);
  y = constrain(y, 0, LCD7_STRIP_H - 1);
  return down && picture;
}
