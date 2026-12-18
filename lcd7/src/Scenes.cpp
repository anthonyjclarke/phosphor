// The firmware's picture scenes, with the PANEL RAW picture under the effects where lcd7/assets has one. The effects keep
// the Amiga theme's places and pixel size. See Board.cpp for how the renaming works.

#include "lcd7.h"
#include "../../firmware/src/boards/touch349/gadget/RetroScene.h"

#define RetroScene_Begin fw_RetroScene_Begin
#define RetroScene_End fw_RetroScene_End
#define RetroWorld_Draw fw_RetroWorld_Draw
#define RetroPicture_Draw fw_RetroPicture_Draw

#include "../../firmware/src/boards/touch349/gadget/RetroScene.cpp"

#undef RetroScene_Begin
#undef RetroScene_End
#undef RetroWorld_Draw
#undef RetroPicture_Draw

// The PANEL RAW picture for an Amiga one (<name>_raw for <name>_amiga); nullptr when there is none or another theme is on.
static const uint8_t *rawFor(const char *amiga)
{
  if (!lcd7_raw() || !amiga) return nullptr;
  String name(amiga);
  name.replace("_amiga", "_raw");
  uint32_t size = 0;
  const uint8_t *pixels = assets::find(name.c_str(), &size);
  return size == vfd::W * vfd::H * 2 ? pixels : nullptr;
}

// Decodes the scene's picture ahead of the firmware, which then finds it done.
static void prepare(RetroArt scene)
{
  static bool was_raw = false;
  if (lcd7_raw() != was_raw) decoded = nullptr;  // both themes go by the same picture descriptor
  was_raw = lcd7_raw();
  const art::Image *img = nullptr;
  const Entry *e = find(scene, &img);
  if (e && decoded != img) {
    decode(img);
    const uint8_t *pixels = rawFor(e->art);
    if (bg && pixels) memcpy(bg, pixels, vfd::W * vfd::H * 2);
  }
}

bool RetroScene_Begin(RetroArt scene)
{
  prepare(scene);
  if (!fw_RetroScene_Begin(scene)) return false;
  if (lcd7_raw()) px::setTheme(px::Theme::Natural);  // the figures in all their colors, not the Amiga's 12 bits
  return true;
}

void RetroScene_End(const char *corner_text)
{
  fw_RetroScene_End(corner_text);
  if (lcd7_raw()) px::setTheme(px::Theme::Amiga);
}

bool RetroWorld_Draw()
{
  prepare(RetroArt::World);
  return fw_RetroWorld_Draw();
}

bool RetroPicture_Draw(const char *name)
{
  static const art::Image RAW = {};  // only marks whose picture is in bg
  static const uint8_t *loaded = nullptr;
  const uint8_t *pixels = rawFor(name);
  if (!pixels) return fw_RetroPicture_Draw(name);
  if (decoded != &RAW || loaded != pixels) {
    if (!bg) bg = (uint16_t *)heap_caps_malloc(vfd::W * vfd::H * 2, MALLOC_CAP_SPIRAM);
    if (!bg) return false;
    memcpy(bg, pixels, vfd::W * vfd::H * 2);
    decoded = &RAW;
    loaded = pixels;
  }
  vfd::noClip();
  memcpy(vfd::canvas(), bg, vfd::W * vfd::H * 2);
  return true;
}
