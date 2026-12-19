// The firmware's clock chip code, unchanged, for a PCF85063A on the I2C header (lcd7/BOARD.md has the wiring). Without one
// the time is counted here. See Board.cpp for how this works.

#include "lcd7.h"
#include <time.h>

#define i2c_master_bus_add_device lcd7_i2c_add_device
#define Rtc_Setup firmwareRtcSetup
#define Rtc_SetTime firmwareRtcSetTime
#define Rtc_GetTime firmwareRtcGetTime
#include "../../firmware/src/hw/i2c_equipment.cpp"
#undef Rtc_Setup
#undef Rtc_SetTime
#undef Rtc_GetTime

static bool fitted = false;

// The firmware keeps local time in the chip and sets it from NTP. Without the chip it is a count of seconds that runs on
// the processor's timer, so it starts from 1970 after a power cut and is right once the network is up.
static int64_t clock_base_s = 0;  // seconds since 1970, as if the local time were UTC

static int64_t uptimeSeconds() { return esp_timer_get_time() / 1000000; }

static int64_t daysFromCivil(int y, int m, int d)
{
  y -= m <= 2;
  int era = y / 400, yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

void Rtc_Setup(I2cMasterBus *bus, uint8_t address)
{
  fitted = lcd7_i2c_fitted(address);
  Serial.printf("lcd7: clock chip %s\n", fitted ? "on" : "not fitted");
  if (fitted) firmwareRtcSetup(bus, address);
}

void Rtc_SetTime(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute, uint8_t second)
{
  if (fitted) return firmwareRtcSetTime(year, month, day, hour, minute, second);
  clock_base_s = daysFromCivil(year, month, day) * 86400 + hour * 3600 + minute * 60 + second - uptimeSeconds();
}

void Rtc_GetTime(rtcTimeStruct_t *out)
{
  if (fitted) return firmwareRtcGetTime(out);
  time_t s = (time_t)(clock_base_s + uptimeSeconds());
  struct tm t;
  gmtime_r(&s, &t);
  *out = { t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, t.tm_wday };
}
