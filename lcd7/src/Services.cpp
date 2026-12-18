// Radio and update check, for a board without a speaker and without releases of its own. Replaces the firmware's
// gadget/Radio.cpp and core/UpdateCheck.cpp.

#include "../../firmware/src/boards/touch349/gadget/Radio.h"
#include "../../firmware/src/core/UpdateCheck.h"

// ---------- radio: every station fails at once, beeps are silent ----------

static int station_now = 3;
static int volume_pct = 60;
static bool tried = false;

void Radio_Begin(I2cMasterBus *, void (*)(bool)) { Serial.println("radio: no speaker on this board"); }
bool Radio_Ready() { return false; }
void Radio_Play(int station)
{
  if (station < 0 || station >= settings::stationCount()) return;
  station_now = station;
  tried = true;
}
void Radio_PlayUrl(const char *) { tried = true; }
void Radio_Stop() { tried = false; }
void Radio_Toggle() { tried = !tried; }
RadioState Radio_State() { return tried ? RadioState::Failed : RadioState::Off; }
bool Radio_On() { return tried; }
int Radio_Station() { return station_now; }
String Radio_Title() { return String(); }
int Radio_Volume() { return volume_pct; }
void Radio_SetVolume(int pct) { volume_pct = constrain(pct, 0, 100); }
void Radio_RampVolume(uint32_t) {}
void Radio_Levels(uint8_t out[RADIO_BANDS]) { memset(out, 0, RADIO_BANDS); }
RadioBeat Radio_Beat() { return RadioBeat{}; }
void Radio_Vu(float &left, float &right) { left = right = 0; }
void Radio_Trace(int8_t out[RADIO_TRACE]) { memset(out, 0, RADIO_TRACE); }
void Radio_Beep(int, int, int, int) {}

// ---------- updates: the published releases are for the 3.49 board and must never be offered here ----------

void UpdateCheck_Begin(bool (*)()) {}
const char *UpdateCheck_Newer() { return ""; }
const char *UpdateCheck_Site() { return "melihkoray.github.io/phosphor"; }
int UpdateCheck_Code() { return 0; }
void UpdateCheck_Heap(uint32_t &before, uint32_t &after) { before = after = 0; }
