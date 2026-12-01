// Black Hole Lab (0.55.3): the look. 0.100.2: Real is the only look (the owner removed the Film look on 30 Nov 2026, DECISIONS.md). The settings file
// keeps its "look" line. An old file's "film" loads as Real.
//
// REAL: the user's spin, the standard thin disc (disc.h) with the colour and brightness shift of each ray (C75 (A9), Riazuelo (53)), true colour by the
// CIE 1931 observer into sRGB (its white is D65), the stated exposure, no lens effects.
#pragma once

#include <string>

namespace blackhole {

enum class Look { Real = 0 };
const char* lookKey(Look l);                        // "real" (the settings file)
bool lookFromKey(const std::string& k, Look& out);  // "real", and 0.100.2: "film" (the removed look) as Real; false if unknown

}  // namespace blackhole
