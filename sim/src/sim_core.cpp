// The Arduino core and FreeRTOS in a browser (see sim/shim/sim.h): time, tasks, memory, storage, HTTP.
//
// There is one thread. The firmware's loop() runs as the main program and every delay() gives the browser its turn
// (Asyncify); the firmware's background tasks (weather, the city lookup) are fibers that run while the main program
// waits, and give way again when they wait themselves. So nothing here needs a lock, and the firmware's own mutexes
// are never contended.

#include <emscripten.h>
#include <emscripten/fiber.h>
#include <vector>
#include "sim.h"

HardwareSerial Serial;
EspClass ESP;
WiFiClass WiFi;
fs::FS LittleFS;

// ------------------------------------------------------------------------------------------------------------- time
static double start_ms = -1;

double sim_now_ms(void)
{
  return emscripten_get_now();
}

uint32_t millis(void)
{
  if (start_ms < 0) start_ms = emscripten_get_now();
  return (uint32_t)(emscripten_get_now() - start_ms);
}

uint32_t micros(void)
{
  if (start_ms < 0) start_ms = emscripten_get_now();
  return (uint32_t)((emscripten_get_now() - start_ms) * 1000.0);
}

static int utc_offset_s = 0;
static bool utc_offset_known = false;

void sim_set_utc_offset(int seconds, bool known)
{
  utc_offset_s = seconds;
  utc_offset_known = known;
}

void sim_wall_time(struct tm *out)
{
  time_t t = time(nullptr);
  if (utc_offset_known) {
    t += utc_offset_s;
    gmtime_r(&t, out);
  } else {
    localtime_r(&t, out);
  }
}

#undef localtime_r
struct tm *sim_localtime_r(const time_t *t, struct tm *out)
{
  if (!utc_offset_known) return localtime_r(t, out);
  time_t shifted = *t + utc_offset_s;
  return gmtime_r(&shifted, out);
}

bool getLocalTime(struct tm *out, uint32_t)
{
  sim_wall_time(out);
  return true;
}

// ------------------------------------------------------------------------------------------------------------ tasks
struct SimTask {
  emscripten_fiber_t fiber;
  TaskFunction_t fn;
  void *arg;
  double wake_ms;
  bool dead;
  void *c_stack, *async_stack;
};

#define TASK_STACK (256 * 1024)
#define TASK_ASYNC_STACK (64 * 1024)
#define MAIN_ASYNC_STACK (256 * 1024)

static emscripten_fiber_t main_fiber;
static bool main_fiber_ready = false;
static std::vector<SimTask *> tasks;
static SimTask *running = nullptr;  // the task whose turn it is, nullptr = the main program

static void ensureMainFiber()
{
  if (main_fiber_ready) return;
  static char async_stack[MAIN_ASYNC_STACK];
  emscripten_fiber_init_from_current_context(&main_fiber, async_stack, sizeof(async_stack));
  main_fiber_ready = true;
}

static void taskEntry(void *arg)
{
  SimTask *t = (SimTask *)arg;
  t->fn(t->arg);
  t->dead = true;  // a task function that returns (FreeRTOS would not allow it) just ends
  emscripten_fiber_swap(&t->fiber, &main_fiber);
}

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char *, uint32_t, void *arg, UBaseType_t, TaskHandle_t *out, BaseType_t)
{
  ensureMainFiber();
  SimTask *t = new SimTask();
  t->fn = fn;
  t->arg = arg;
  t->wake_ms = 0;
  t->dead = false;
  t->c_stack = malloc(TASK_STACK);
  t->async_stack = malloc(TASK_ASYNC_STACK);
  emscripten_fiber_init(&t->fiber, taskEntry, t, t->c_stack, TASK_STACK, t->async_stack, TASK_ASYNC_STACK);
  tasks.push_back(t);
  if (out) *out = t;
  return pdPASS;
}

void vTaskDelete(TaskHandle_t task)
{
  SimTask *t = task ? task : running;
  if (!t) return;
  t->dead = true;
  if (t == running) emscripten_fiber_swap(&t->fiber, &main_fiber);  // never comes back
}

// Main program only: every task that is due runs until it waits again.
static void runTasks()
{
  for (size_t i = 0; i < tasks.size(); i++) {
    SimTask *t = tasks[i];
    if (t->dead || t->wake_ms > emscripten_get_now()) continue;
    running = t;
    emscripten_fiber_swap(&main_fiber, &t->fiber);
    running = nullptr;
  }
  for (size_t i = 0; i < tasks.size();) {
    if (tasks[i]->dead) {
      free(tasks[i]->c_stack);
      free(tasks[i]->async_stack);
      delete tasks[i];
      tasks.erase(tasks.begin() + i);
    } else {
      i++;
    }
  }
}

void delay(uint32_t ms)
{
  if (running) {  // a task: sleep until then, the main program carries on
    running->wake_ms = emscripten_get_now() + ms;
    emscripten_fiber_swap(&running->fiber, &main_fiber);
    return;
  }
  ensureMainFiber();
  const double until = emscripten_get_now() + ms;
  for (;;) {
    runTasks();
    double left = until - emscripten_get_now();
    if (left <= 0) break;
    emscripten_sleep((unsigned)(left < 1 ? 1 : left > 20 ? 20 : left));  // the browser's turn: draw, take input
  }
}

void delayMicroseconds(uint32_t us)
{
  const double until = emscripten_get_now() + us / 1000.0;
  while (emscripten_get_now() < until) {
  }
}

void yield(void) {}

void vTaskDelayUntil(TickType_t *previous_wake, TickType_t ticks)
{
  *previous_wake += ticks;
  int32_t left = (int32_t)(*previous_wake - millis());
  if (left < 0) *previous_wake = millis();  // it fell behind (a hidden browser tab): start again from now
  delay(left > 0 ? left : 1);
}

void vTaskDelay(TickType_t ticks) { delay(ticks); }
TickType_t xTaskGetTickCount(void) { return millis(); }

struct SimSemaphore {
  unsigned count, max;
};

SemaphoreHandle_t xSemaphoreCreateCounting(UBaseType_t max_count, UBaseType_t initial) { return new SimSemaphore{ initial, max_count }; }
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return new SimSemaphore{ 1, 1 }; }
SemaphoreHandle_t xSemaphoreCreateBinary(void) { return new SimSemaphore{ 0, 1 }; }
void vSemaphoreDelete(SemaphoreHandle_t s) { delete s; }

BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t ticks)
{
  if (!s) return pdFALSE;
  const double until = ticks == portMAX_DELAY ? 1e300 : emscripten_get_now() + ticks;
  while (s->count == 0) {
    if (emscripten_get_now() >= until) return pdFALSE;
    delay(1);
  }
  s->count--;
  return pdTRUE;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t s)
{
  if (!s || s->count >= s->max) return pdFALSE;
  s->count++;
  return pdTRUE;
}

BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t s, BaseType_t *woken)
{
  if (woken) *woken = pdFALSE;
  return xSemaphoreGive(s);
}

// ------------------------------------------------------------------------------------------- memory, random, system
void *heap_caps_malloc(size_t size, uint32_t) { return malloc(size); }
void *heap_caps_calloc(size_t n, size_t size, uint32_t) { return calloc(n, size); }
void heap_caps_free(void *p) { free(p); }
size_t heap_caps_get_free_size(uint32_t) { return 256 * 1024; }
size_t heap_caps_get_largest_free_block(uint32_t) { return 128 * 1024; }
void *ps_malloc(size_t size) { return malloc(size); }
void *ps_calloc(size_t n, size_t size) { return calloc(n, size); }
void *ps_realloc(void *p, size_t size) { return realloc(p, size); }

uint32_t esp_random(void)
{
  return (uint32_t)(emscripten_random() * 4294967296.0);
}

long random(long hi) { return hi > 0 ? (long)(esp_random() % (uint32_t)hi) : 0; }
long random(long lo, long hi) { return hi > lo ? lo + random(hi - lo) : lo; }

static uint32_t cpu_mhz = 240;
bool setCpuFrequencyMhz(uint32_t mhz)
{
  cpu_mhz = mhz;
  return true;
}
uint32_t getCpuFrequencyMhz(void) { return cpu_mhz; }

esp_err_t esp_task_wdt_init(const esp_task_wdt_config_t *) { return ESP_OK; }
esp_err_t esp_task_wdt_reconfigure(const esp_task_wdt_config_t *) { return ESP_OK; }
esp_err_t esp_task_wdt_add(TaskHandle_t) { return ESP_OK; }
esp_err_t esp_task_wdt_reset(void) { return ESP_OK; }
esp_reset_reason_t esp_reset_reason(void) { return ESP_RST_POWERON; }

EM_JS(void, sim_reload_js, (), { setTimeout(() => location.reload(), 50); });
void sim_reload(void)
{
  sim_reload_js();
  for (;;) delay(1000);  // a restart does not return
}

size_t HardwareSerial::printf(const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  int n = vprintf(fmt, ap);
  va_end(ap);
  return n < 0 ? 0 : n;
}

void String::fromInt(long long v, int base)
{
  if (base == 10) {
    s_ = std::to_string(v);
    return;
  }
  unsigned long long u = (unsigned long long)v;
  if (base == 16 || base == 8 || base == 2) {
    if (u == 0) s_ = "0";
    while (u) {
      s_.insert(s_.begin(), "0123456789abcdef"[u % base]);
      u /= base;
    }
  } else {
    s_ = std::to_string(v);
  }
}

void String::fromFloat(double v, int decimals)
{
  char buf[48];
  snprintf(buf, sizeof(buf), "%.*f", decimals < 0 ? 0 : decimals, v);
  s_ = buf;
}

// ---------------------------------------------------------------------------------------------------------- storage
// Keys are "phosphor/<kind>/<name>" in localStorage. Where the browser refuses storage (some private windows), the
// values live in memory until the page closes.
EM_JS(char *, store_get, (const char *key), {
  const k = 'phosphor/' + UTF8ToString(key);
  Module.simMem = Module.simMem || {};
  let v = null;
  try { v = localStorage.getItem(k); } catch (e) { v = k in Module.simMem ? Module.simMem[k] : null; }
  return v === null ? 0 : stringToNewUTF8(v);
});
EM_JS(void, store_set, (const char *key, const char *value), {
  const k = 'phosphor/' + UTF8ToString(key), v = UTF8ToString(value);
  Module.simMem = Module.simMem || {};
  try { localStorage.setItem(k, v); } catch (e) { Module.simMem[k] = v; }
});
EM_JS(void, store_remove, (const char *prefix, int whole_prefix), {
  const p = 'phosphor/' + UTF8ToString(prefix);
  Module.simMem = Module.simMem || {};
  for (const k of Object.keys(Module.simMem)) if (whole_prefix ? k.startsWith(p) : k === p) delete Module.simMem[k];
  try {
    if (!whole_prefix) return localStorage.removeItem(p);
    for (let i = localStorage.length - 1; i >= 0; i--) {
      const k = localStorage.key(i);
      if (k.startsWith(p)) localStorage.removeItem(k);
    }
  } catch (e) {}
});

static bool storeRead(const String &key, String &out)
{
  char *v = store_get(key.c_str());
  if (!v) return false;
  out = v;
  free(v);
  return true;
}

bool Preferences::begin(const char *name, bool, const char *)
{
  ns_ = String("nvs/") + name + "/";
  return true;
}

bool Preferences::clear()
{
  store_remove(ns_.c_str(), 1);
  return true;
}

bool Preferences::remove(const char *key)
{
  store_remove((ns_ + key).c_str(), 0);
  return true;
}

bool Preferences::isKey(const char *key)
{
  String v;
  return storeRead(ns_ + key, v);
}

size_t Preferences::putNumber(const char *key, double v)
{
  char buf[40];
  snprintf(buf, sizeof(buf), "%.9g", v);
  store_set((ns_ + key).c_str(), buf);
  return 1;
}

double Preferences::getNumber(const char *key, double d)
{
  String v;
  return storeRead(ns_ + key, v) ? atof(v.c_str()) : d;
}

size_t Preferences::putString(const char *key, const char *v)
{
  store_set((ns_ + key).c_str(), v);
  return strlen(v);
}

String Preferences::getString(const char *key, const String &d)
{
  String v;
  return storeRead(ns_ + key, v) ? v : d;
}

fs::File fs::FS::open(const String &path, const char *mode)
{
  bool writing = mode && (mode[0] == 'w' || mode[0] == 'a');
  String body;
  bool there = storeRead("fs" + path, body);
  if (writing && mode[0] == 'w') body = "";
  return File(path, writing, there, body);
}

void fs::File::close()
{
  if (open_ && writing_) store_set(("fs" + path_).c_str(), body_.c_str());
  open_ = false;
}

bool fs::FS::exists(const String &path)
{
  String body;
  return storeRead("fs" + path, body);
}

bool fs::FS::remove(const String &path)
{
  store_remove(("fs" + path).c_str(), 0);
  return true;
}

bool fs::FS::rename(const String &from, const String &to)
{
  String body;
  if (!storeRead("fs" + from, body)) return false;
  store_set(("fs" + to).c_str(), body.c_str());
  store_remove(("fs" + from).c_str(), 0);
  return true;
}

// ------------------------------------------------------------------------------------------------------------- HTTP
// On a page served over HTTPS a plain http:// request would be blocked, so it is asked for over HTTPS instead (the
// weather service answers on both).
EM_JS(int, http_start, (const char *url), {
  let u = UTF8ToString(url);
  if (location.protocol === 'https:') u = u.replace(/^http:/, 'https:');
  Module.simHttp = Module.simHttp || { next: 1, jobs: {} };
  const id = Module.simHttp.next++, job = Module.simHttp.jobs[id] = { code: 0, body: '' };
  fetch(u).then(r => r.text().then(t => { job.body = t; job.code = r.status; })).catch(() => { job.code = -1; });
  return id;
});
EM_JS(int, http_code, (int id), { const j = Module.simHttp.jobs[id]; return j ? j.code : -1; });
EM_JS(char *, http_body, (int id), { return stringToNewUTF8(Module.simHttp.jobs[id].body); });
EM_JS(void, http_drop, (int id), { if (Module.simHttp) delete Module.simHttp.jobs[id]; });

bool HTTPClient::begin(const String &url)
{
  url_ = url;
  return url.length() > 0;
}

int HTTPClient::GET()
{
  end();
  id_ = http_start(url_.c_str());
  const double until = emscripten_get_now() + timeout_ms_;
  int code = 0;
  while ((code = http_code(id_)) == 0) {
    if (emscripten_get_now() > until) return -11;  // HTTPC_ERROR_READ_TIMEOUT
    delay(20);
  }
  if (code > 0) {
    char *body = http_body(id_);
    body_ = body;
    free(body);
  }
  return code;
}

void HTTPClient::end()
{
  if (id_ >= 0) http_drop(id_);
  id_ = -1;
}

// ----------------------------------------------------------------------------------------------------- the program
void setup();
void loop();

int main()
{
  ensureMainFiber();
  setup();
  for (;;) loop();
}
