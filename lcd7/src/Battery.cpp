// The firmware's battery code, unchanged, reading the Sensor AD pin. The board brings a third of the battery's voltage to
// the test point TP1 but not to a pin, so this needs a wire from one to the other (lcd7/BOARD.md). Without it there is
// nothing to read, and the battery is always full and on the cable. See Board.cpp for how this works.

#include "lcd7.h"
#include <esp_adc/adc_oneshot.h>
#include <driver/gpio.h>

#define SENSOR_AD_PIN 6  // ADC1 channel 5

#define ADC_CHANNEL_3 ADC_CHANNEL_5
#define Adc_PortInit firmwareAdcPortInit
#define Adc_Update firmwareAdcUpdate
#define Adc_GetBatteryVoltage firmwareAdcGetBatteryVoltage
#define Adc_GetSmoothedVoltage firmwareAdcGetSmoothedVoltage
#define Adc_GetBatteryLevel firmwareAdcGetBatteryLevel
#define Adc_IsCharging firmwareAdcIsCharging
#include "../../firmware/src/hw/adc_bsp.cpp"
#undef Adc_PortInit
#undef Adc_Update
#undef Adc_GetBatteryVoltage
#undef Adc_GetSmoothedVoltage
#undef Adc_GetBatteryLevel
#undef Adc_IsCharging

static bool wired = false;

// A pin with nothing on it follows the chip's own weak pull-down to 0 V, while the battery's divider holds it up to about
// 0.5 V. Without the pull it must then read as a battery, and not as some other sensor on that header.
void Adc_PortInit(float divider)
{
  firmwareAdcPortInit(divider);
  const gpio_num_t pin = (gpio_num_t)SENSOR_AD_PIN;
  gpio_pullup_dis(pin);
  gpio_pulldown_en(pin);
  delay(5);
  const float pulled = firmwareAdcGetBatteryVoltage(nullptr) / divider;
  gpio_pulldown_dis(pin);
  delay(5);
  const float volts = firmwareAdcGetBatteryVoltage(nullptr);
  wired = pulled > 0.25f && volts > 2.5f && volts < 4.5f;
  if (wired) Serial.printf("lcd7: battery %.2f V\n", volts);
  else Serial.println("lcd7: battery not measured");
}

void Adc_Update(void)
{
  if (wired) firmwareAdcUpdate();
}
float Adc_GetBatteryVoltage(int *data)
{
  if (wired) return firmwareAdcGetBatteryVoltage(data);
  if (data) *data = 0;
  return 4.18f;
}
float Adc_GetSmoothedVoltage(void) { return wired ? firmwareAdcGetSmoothedVoltage() : 4.18f; }
uint8_t Adc_GetBatteryLevel(void) { return wired ? firmwareAdcGetBatteryLevel() : 100; }
bool Adc_IsCharging(void) { return wired ? firmwareAdcIsCharging() : true; }
