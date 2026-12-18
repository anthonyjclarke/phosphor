// The firmware's themes plus PANEL RAW: pictures at the panel's full resolution and colors. To the rest of the firmware
// it is the Amiga theme (current() and the key say so), as some 150 places there draw by theme; only its name, its
// pictures (Scenes.cpp) and the colors of the moving figures differ. See Board.cpp for how the renaming works.

#include "lcd7.h"
#include <Preferences.h>
#include "../../firmware/src/boards/touch349/gadget/Theme.h"

namespace theme {
Id fw_fromName(const String &name);  // used before its definition
}

#define set fw_set
#define def fw_def
#define fromName fw_fromName

#include "../../firmware/src/boards/touch349/gadget/Theme.cpp"

#undef set
#undef def
#undef fromName

static bool raw = false;

bool lcd7_raw()
{
  static bool loaded = false;  // nothing draws before theme::begin() has opened the settings
  if (!loaded) raw = theme::prefs.getBool("raw", false);
  loaded = true;
  return raw && theme::current() == theme::AMIGA;
}

namespace theme {

static bool by_name = false, name_raw = false;  // fromName() was just asked, and for PANEL RAW

Id fromName(const String &name)
{
  name_raw = name.equalsIgnoreCase("raw");
  Id id = name_raw ? AMIGA : fw_fromName(name);
  by_name = id < COUNT;
  return id;
}

// The menu asks for the theme before or after current(), which cannot be PANEL RAW: its place is after AMIGA.
void set(Id id)
{
  const bool was_raw = lcd7_raw();
  bool next_raw = false;
  if (by_name) next_raw = name_raw;
  else if (was_raw) id = id == C64 ? AMIGA : id;
  else if ((cur == AMIGA && id == ATARI) || (cur == ATARI && id == AMIGA)) id = AMIGA, next_raw = true;
  by_name = false;
  raw = next_raw;
  prefs.putBool("raw", raw);
  fw_set(id);
}

const Def &def(Id id)
{
  static const Def RAW = [] {
    Def d = fw_def(AMIGA);
    d.name = "PANEL RAW";
    return d;
  }();
  return id == AMIGA && lcd7_raw() ? RAW : fw_def(id);
}

}  // namespace theme
