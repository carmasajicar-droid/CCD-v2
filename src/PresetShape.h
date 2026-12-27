#pragma once
#include "Model.h"

namespace ccd {
var feelToVar(const Expression&);
Expression feelFromVar(const var&);
// The section mask uses 1=mapping/mixer, 2=sound, 4=FX, 8=modulation.
// Pattern (16) and names of macros live outside the audio settings.
var captureShape(const Settings&, const std::array<Sound,128>&, int selected=-1, const var& prior={});
void applyShape(Settings&, const std::array<Sound,128>&, const var& shape, int sections, bool exact);
void morphShape(Settings& out, const Settings& a, const Settings& b, float mix, int sections);
// Pin edited controls at both endpoints. Unrelated controls continue to follow Amount.
bool pinShapeEdits(Settings& a,Settings& b,const Settings& before,const Settings& now);
void randomShape(Settings&, const std::array<Sound,128>&, float amount, int sections);
}
