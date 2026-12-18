// The parts of the firmware that are all radio hardware or network server, done the browser's way (see
// sim/shim/sim.h). Each block replaces one firmware file and keeps its header: net.cpp, Audio.cpp, UpdateCheck.cpp,
// Improv.cpp and gadget/Radio.cpp.

#include <emscripten.h>
#include "sim.h"
#include "../../firmware/src/core/Audio.h"
#include "../../firmware/src/core/Board.h"
#include "../../firmware/src/core/Improv.h"
#include "../../firmware/src/core/UpdateCheck.h"
#include "../../firmware/src/core/net.h"
#include "../../firmware/src/core/state.h"
#include "../../firmware/src/boards/touch349/gadget/Radio.h"

// ---------------------------------------------------------------------------------------------------------- net.cpp
// There is no Wi-Fi to set up and no HTTP server. What the board's HTTP API is used for by its own settings page
// (read and write the settings, send a command) the simulator page asks for through Module.simCall(); the requests
// wait in a queue and are answered here, on the loop, like the board answers HTTP from its loop.
EM_JS(int, req_next, (), {
  const q = Module.simRequests;
  if (!q || !q.length) return 0;
  Module.simRequest = q.shift();
  return 1;
});
EM_JS(char *, req_field, (int n), {
  const r = Module.simRequest;
  return stringToNewUTF8(String([r.kind, r.a, r.b][n] ?? ''));
});
EM_JS(void, req_reply, (int ok, const char *text), { Module.simRequest.resolve({ ok: !!ok, text: UTF8ToString(text) }); });

static String field(int n)
{
  char *s = req_field(n);
  String out = s;
  free(s);
  return out;
}

// POSIX TZ as Settings.cpp writes it, "<+03>-3" or "<+0530>-5:30": the number after '>' counts west of UTC.
static bool utcOffsetOf(const char *posix_tz, int &seconds)
{
  const char *p = strchr(posix_tz, '>');
  if (!p) return false;
  int h = 0, m = 0;
  if (sscanf(p + 1, "%d:%d", &h, &m) < 1) return false;
  bool west = p[1] != '-';
  seconds = (abs(h) * 3600 + m * 60) * (west ? -1 : 1);
  return true;
}

static void applyTimezone(const char *posix_tz)
{
  int seconds = 0;
  bool known = utcOffsetOf(posix_tz, seconds);
  sim_set_utc_offset(seconds, known);  // not known (nothing saved yet): the computer's own time zone
}

void Net_Begin(bool)
{
  Preferences prefs;
  prefs.begin("rlcd", false);
  state.name = prefs.getString("name", "phosphor-sim");
  applyTimezone(prefs.getString("tz", "").c_str());
  prefs.end();
  state.home = Mode::Clock;
  state.mode = Mode::Clock;
  state.image = (uint8_t *)ps_calloc(1, board().frameBytes());
  state.dirty = true;
}

void Net_Loop()
{
  while (req_next()) {
    String kind = field(0), a = field(1), b = field(2), reply;
    bool ok = true;
    if (kind == "settings") {
      reply = board().settingsText();
    } else if (kind == "apply") {
      ok = board().applySettings(a, reply);
      if (ok) state.dirty = true;
      else if (!reply.length()) reply = "not supported";
    } else if (kind == "cmd") {
      reply = board().command(a, b);
      ok = reply.length() > 0;
      if (!ok) reply = "unknown command";
    } else if (kind == "settings-page") {
      const char *page = board().settingsPage();
      ok = page != nullptr;
      reply = ok ? page : "";
    } else {
      ok = false;
      reply = "unknown request";
    }
    req_reply(ok, reply.c_str());
  }
}

bool Net_Connected() { return true; }
String Net_Ip() { return WiFi.localIP().toString(); }
int Net_Rssi() { return WiFi.RSSI(); }

// On the board this forgets the network and restarts into the setup screen; here it is just the restart.
void Net_ResetWifi() { ESP.restart(); }

void Net_SetTimezone(const char *posix_tz)
{
  Preferences prefs;
  prefs.begin("rlcd", false);
  if (prefs.getString("tz", "") != posix_tz) prefs.putString("tz", posix_tz);
  prefs.end();
  applyTimezone(posix_tz);
  Serial.printf("time zone: %s\n", posix_tz);
}

// -------------------------------------------------------------------------------- Audio.cpp, UpdateCheck, Improv
// This board has no speaker of the Audio.cpp kind (its sound is the radio's codec, below).
bool Audio_Begin() { return false; }
bool Audio_Ready() { return false; }
bool Audio_Play(const int16_t *, size_t, uint32_t) { return false; }
void Audio_StopPlayback() {}
bool Audio_Playing() { return false; }
int Audio_Level() { return 0; }
void Audio_SetVolume(int, bool) {}
int Audio_Volume() { return 0; }
void Audio_Beep(int, int) {}

// The simulator is always the source it was built from, so it never reports a newer release.
void UpdateCheck_Begin(bool (*)()) {}
const char *UpdateCheck_Newer() { return ""; }
const char *UpdateCheck_Site() { return ""; }
int UpdateCheck_Code() { return 0; }
void UpdateCheck_Heap(uint32_t &before, uint32_t &after) { before = after = 0; }

void Improv_Poll() {}
bool Improv_Busy() { return false; }

// -------------------------------------------------------------------------------------------------------- Radio.cpp
// The browser plays the stream and the beeps (sim/web/sim.js, Module.simRadio). The spectrum, the meters and the
// beat come from the real sound where the station lets a web page look at it, and are made up to look alive where
// it does not. Song titles are not available to a web page.
EM_JS(void, radio_js_play, (const char *url, int volume, int ramp_ms), { Module.simRadio.play(UTF8ToString(url), volume, ramp_ms); });
EM_JS(void, radio_js_stop, (), { Module.simRadio.stop(); });
EM_JS(int, radio_js_state, (), { return Module.simRadio.state(); });  // a RadioState
EM_JS(void, radio_js_volume, (int volume, int ramp_ms), { Module.simRadio.volume(volume, ramp_ms); });
EM_JS(void, radio_js_beep, (int hz, int ms, int count, int gap_ms, int volume), { Module.simRadio.beep(hz, ms, count, gap_ms, volume); });
// Fills levels[14] (0..10), trace[128] (-100..100) and meter[6]: left, right (0..1), beat on, bpm, phase, count.
EM_JS(void, radio_js_meters, (uint8_t *levels, int8_t *trace, float *meter), {
  Module.simRadio.meters(HEAPU8.subarray(levels, levels + 14), HEAP8.subarray(trace, trace + 128), HEAPF32.subarray(meter >> 2, (meter >> 2) + 6));
});

static bool radio_ready = false, want_on = false;
static int station = 3, volume_pct = 60;

void Radio_Begin(I2cMasterBus *, void (*)(bool))
{
  radio_ready = true;
  Serial.println("radio: ready (the browser plays it)");
}

bool Radio_Ready() { return radio_ready; }

void Radio_Play(int idx)
{
  if (idx < 0 || idx >= settings::stationCount()) return;
  station = idx;
  want_on = true;
  radio_js_play(settings::station(idx).url.c_str(), volume_pct, 0);
}

void Radio_PlayUrl(const char *url)
{
  want_on = true;
  radio_js_play(url, volume_pct, 0);
}

void Radio_Stop()
{
  want_on = false;
  radio_js_stop();
}

void Radio_Toggle()
{
  if (Radio_On()) Radio_Stop();
  else Radio_Play(station);
}

RadioState Radio_State() { return want_on ? (RadioState)radio_js_state() : RadioState::Off; }
bool Radio_On() { return want_on; }
int Radio_Station() { return station; }
String Radio_Title() { return String(); }
int Radio_Volume() { return volume_pct; }

void Radio_SetVolume(int pct)
{
  volume_pct = constrain(pct, 0, 100);
  radio_js_volume(volume_pct, 0);
}

// From silence up to the volume over this long (the alarm).
void Radio_RampVolume(uint32_t ms) { radio_js_volume(volume_pct, (int)ms); }

static uint8_t m_levels[RADIO_BANDS];
static int8_t m_trace[RADIO_TRACE];
static float m_meter[6];

static bool meters()
{
  if (Radio_State() != RadioState::Playing) return false;
  radio_js_meters(m_levels, m_trace, m_meter);
  return true;
}

void Radio_Levels(uint8_t out[RADIO_BANDS])
{
  bool live = meters();
  for (int i = 0; i < RADIO_BANDS; i++) out[i] = live ? m_levels[i] : 0;
}

void Radio_Vu(float &left, float &right)
{
  bool live = meters();
  left = live ? m_meter[0] : 0;
  right = live ? m_meter[1] : 0;
}

void Radio_Trace(int8_t out[RADIO_TRACE])
{
  bool live = meters();
  for (int i = 0; i < RADIO_TRACE; i++) out[i] = live ? m_trace[i] : 0;
}

RadioBeat Radio_Beat()
{
  RadioBeat b{};
  if (!meters()) return b;
  b.on = m_meter[2] > 0.5f;
  b.bpm = m_meter[3];
  b.phase = m_meter[4];
  b.count = (uint32_t)m_meter[5];
  b.strength = b.on ? 1.0f : 0.0f;
  return b;
}

void Radio_Beep(int hz, int ms, int count, int gap_ms) { radio_js_beep(hz, ms, count, gap_ms, volume_pct); }
