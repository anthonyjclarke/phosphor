// The firmware's picture scenes, with the PANEL RAW picture under the effects where lcd7/assets has one. The effects keep
// the Amiga theme's places and pixel size. See Board.cpp for how the renaming works.

#include "lcd7.h"
#include "../../firmware/src/boards/touch349/gadget/RetroScene.h"

#define RetroScene_Begin fw_RetroScene_Begin
#define RetroScene_End fw_RetroScene_End

#include "../../firmware/src/boards/touch349/gadget/RetroScene.cpp"

#undef RetroScene_Begin
#undef RetroScene_End

// Copies <scene>_raw over the decoded <scene>_amiga; without one the Amiga picture stays.
static void loadRaw(const char *amiga)
{
  String name(amiga);
  name.replace("_amiga", "_raw");
  uint32_t size = 0;
  const uint8_t *pixels = assets::find(name.c_str(), &size);
  if (pixels && size == vfd::W * vfd::H * 2) memcpy(bg, pixels, size);
}

bool RetroScene_Begin(RetroArt scene)
{
  static bool was_raw = false;
  if (lcd7_raw() != was_raw) decoded = nullptr;  // both themes go by the same picture descriptor
  was_raw = lcd7_raw();
  const art::Image *img = nullptr;
  const Entry *e = find(scene, &img);
  if (e && decoded != img) {
    decode(img);
    if (bg && was_raw) loadRaw(e->art);
  }
  if (!fw_RetroScene_Begin(scene)) return false;
  if (was_raw) px::setTheme(px::Theme::Natural);  // the figures in all their colors, not the Amiga's 12 bits
  return true;
}

void RetroScene_End(const char *corner_text)
{
  fw_RetroScene_End(corner_text);
  if (lcd7_raw()) px::setTheme(px::Theme::Amiga);
}
