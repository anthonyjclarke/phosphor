// The update check, which is off: the published releases are for the 3.49 board and must never be offered here. Replaces the
// firmware's core/UpdateCheck.cpp.

#include "../../firmware/src/core/UpdateCheck.h"

void UpdateCheck_Begin(bool (*)()) {}
const char *UpdateCheck_Newer() { return ""; }
const char *UpdateCheck_Site() { return "melihkoray.github.io/phosphor"; }
int UpdateCheck_Code() { return 0; }
void UpdateCheck_Heap(uint32_t &before, uint32_t &after) { before = after = 0; }
