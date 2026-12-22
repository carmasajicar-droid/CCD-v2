#pragma once
#include "Model.h"

namespace ccd {
var feelToVar(const Expression&);
Expression feelFromVar(const var&);
// The section mask uses 1=mapping/mixer, 2=sound, 4=FX, 8=modulation.
// Pattern (16) and names of macros live outside the audio settings.
var captureShape(const Settings&, const std::array<Sound,128>&, int selected=-1);
void applyShape(Settings&, const std::array<Sound,128>&, const var& shape, int sections, bool exact);
void morphShape(Settings& out, const Settings& a, const Settings& b, float mix, int sections);
void randomShape(Settings&, const std::array<Sound,128>&, float amount, int sections);
}
