// The controls under the picture, for what the 3.49 board has and this one has not: the PWR and BOOT buttons, and a
// body to knock on, shake and tilt. All of it runs in the firmware's loop, from its touch poll.

#include "lcd7.h"
#include <U8g2lib.h>
#include "../../firmware/src/boards/touch349/Touch349Board.h"

#define AREA_W LCD7_STRIP_W
#define AREA_H 116
#define AREA_X LCD7_STRIP_X
#define AREA_Y (LCD7_STRIP_Y + LCD7_STRIP_H + 24)

#define BUTTON_W 148
#define BUTTON_STEP 164  // 4 of them fill the width
#define BUTTON_H 56
#define ROW2_Y 72
#define ROW2_H 44
#define SLIDER_W (3 * BUTTON_STEP - 16)
#define KNOB_W 20
#define TRACK_Y (ROW2_Y + 32)

#define TILT_STEP 5
#define TILT_SNAP 10  // this close to level is level

enum Control { SCREEN, LIGHT, KNOCK, SHAKE, TILT, LEVEL, NONE };
static const char *LABELS[] = { "SCREEN", "LIGHT", "KNOCK", "SHAKE", "", "LEVEL" };

static Control held = NONE;
static bool dirty = true;
static int drawn_light = 0;

// ---------- keys ----------

// A tap on SCREEN or LIGHT is one short press of PWR or BOOT, never a hold: holding BOOT wipes the Wi-Fi, which a palm
// on the glass must not do. The press is timed from when the firmware first sees it, so a slow frame cannot hide it.
#define PRESS_MS 60
struct Key {
  bool pressed;
  uint32_t seen_ms;
};
static Key pwr = {}, boot = {};

static void press(Key &k) { k = { true, 0 }; }

static int readKey(Key &k)
{
  if (!k.pressed) return HIGH;
  if (!k.seen_ms) {
    k.seen_ms = millis() | 1;
  } else if (millis() - k.seen_ms > PRESS_MS) {
    k.pressed = false;
    return HIGH;
  }
  return LOW;
}

int lcd7_key(int pin) { return pin == 16 ? readKey(pwr) : pin == 0 ? readKey(boot) : HIGH; }

// ---------- drawing ----------

static u8g2_t u8g2;
static uint8_t *bits = nullptr;
static uint16_t *canvas = nullptr;

static uint8_t displayCb(u8x8_t *u8x8, uint8_t msg, uint8_t, void *)
{
  static u8x8_display_info_t info = {};
  if (msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) {
    info.tile_width = AREA_W / 8;
    info.tile_height = (AREA_H + 7) / 8;
    info.pixel_width = AREA_W;
    info.pixel_height = AREA_H;
    u8x8_d_helper_display_setup_memory(u8x8, &info);
  }
  return 1;
}

static uint8_t noBytes(u8x8_t *, uint8_t, uint8_t, void *) { return 1; }

static bool beginDrawing()
{
  const int tiles_h = (AREA_H + 7) / 8;
  bits = (uint8_t *)ps_calloc(AREA_W, tiles_h);
  canvas = (uint16_t *)ps_malloc(AREA_W * AREA_H * 2);
  if (!bits || !canvas) return false;
  u8x8_Setup(u8g2_GetU8x8(&u8g2), displayCb, u8x8_dummy_cb, noBytes, u8x8_dummy_cb);
  u8g2_SetupBuffer(&u8g2, bits, tiles_h, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
  return true;
}

// Paints what U8g2 has drawn onto the canvas in one color, and starts the next layer.
static void layer(uint16_t color)
{
  color = lcd7_dim(color);
  for (int y = 0; y < AREA_H; y++) {
    const uint8_t *band = bits + (y / 8) * AREA_W;
    for (int x = 0; x < AREA_W; x++) {
      if (band[x] >> (y & 7) & 1) canvas[y * AREA_W + x] = color;
    }
  }
  u8g2_ClearBuffer(&u8g2);
}

static void boxOf(Control c, int &x, int &y, int &h)
{
  x = (c == LEVEL ? 3 : (int)c) * BUTTON_STEP;
  y = c == LEVEL ? ROW2_Y : 0;
  h = c == LEVEL ? ROW2_H : BUTTON_H;
}

static void labels(bool of_held)
{
  u8g2_SetFont(&u8g2, u8g2_font_helvB12_te);
  for (Control c : { SCREEN, LIGHT, KNOCK, SHAKE, LEVEL }) {
    if ((c == held) != of_held) continue;
    int x, y, h;
    boxOf(c, x, y, h);
    u8g2_DrawUTF8(&u8g2, x + (BUTTON_W - u8g2_GetUTF8Width(&u8g2, LABELS[c])) / 2, y + h / 2 + 6, LABELS[c]);
  }
}

static void draw()
{
  if (!bits && !beginDrawing()) return;
  memset(canvas, 0, AREA_W * AREA_H * 2);
  u8g2_ClearBuffer(&u8g2);

  for (Control c : { SCREEN, LIGHT, KNOCK, SHAKE, LEVEL }) {
    int x, y, h;
    boxOf(c, x, y, h);
    u8g2_DrawRFrame(&u8g2, x, y, BUTTON_W, h, 4);
  }
  u8g2_DrawBox(&u8g2, KNOB_W / 2, TRACK_Y - 1, SLIDER_W - KNOB_W, 2);
  u8g2_DrawBox(&u8g2, SLIDER_W / 2 - 1, TRACK_Y - 8, 2, 16);
  layer(Touch349Board::RULE);

  if (held != NONE && held != TILT) {
    int x, y, h;
    boxOf(held, x, y, h);
    u8g2_DrawRBox(&u8g2, x, y, BUTTON_W, h, 4);
  }
  const int tilt = lcd7_tilt();
  u8g2_DrawRBox(&u8g2, (tilt + 180) * (SLIDER_W - KNOB_W) / 360, TRACK_Y - 12, KNOB_W, 24, 4);
  layer(Touch349Board::AMBER);

  labels(true);
  layer(0x0000);

  char text[16];
  snprintf(text, sizeof(text), "TILT %d°", tilt);
  u8g2_SetFont(&u8g2, u8g2_font_helvB12_te);
  u8g2_DrawUTF8(&u8g2, 0, ROW2_Y + 12, text);
  labels(false);
  layer(Touch349Board::DIM);

  lcd7_draw_below(canvas, AREA_X, AREA_Y, AREA_W, AREA_H);
}

void lcd7_controls_tick()
{
  const int light = lcd7_light();
  if (!light || (!dirty && light == drawn_light)) return;
  draw();
  dirty = false;
  drawn_light = light;
}

// ---------- touch ----------

static void slide(int x)
{
  int t = (constrain(x, KNOB_W / 2, SLIDER_W - KNOB_W / 2) - KNOB_W / 2) * 360 / (SLIDER_W - KNOB_W) - 180;
  t = (int)lroundf((float)t / TILT_STEP) * TILT_STEP;
  if (abs(t) <= TILT_SNAP) t = 0;
  if (t == lcd7_tilt()) return;
  lcd7_set_tilt(t);
  dirty = true;
}

bool lcd7_controls_down(int x, int y)
{
  x -= AREA_X;
  y -= AREA_Y;
  if (x < 0 || x >= AREA_W || y < 0 || y >= AREA_H) return false;
  const int col = min(x / BUTTON_STEP, 3);
  held = y < (BUTTON_H + ROW2_Y) / 2 ? (Control)col : col < 3 ? TILT : LEVEL;
  switch (held) {
    case SCREEN: press(pwr); break;
    case LIGHT: press(boot); break;
    case KNOCK: lcd7_knock(); break;
    case SHAKE: lcd7_shake(); break;
    case TILT: slide(x); break;
    case LEVEL: lcd7_set_tilt(0); break;
    default: break;
  }
  dirty = true;
  return true;
}

void lcd7_controls_move(int x)
{
  if (held == TILT) slide(x - AREA_X);
}

void lcd7_controls_up()
{
  held = NONE;
  dirty = true;
}
