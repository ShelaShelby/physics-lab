// Black Hole Lab (0.55.3): the look (looks.h). 0.100.2: Real only.
#include "blackhole/looks.h"

namespace blackhole {

const char* lookKey(Look) { return "real"; }
bool lookFromKey(const std::string& k, Look& out) {
    if (k == "real" || k == "film") { out = Look::Real; return true; }   // 0.100.2: the Film look is gone, an old file's "film" is Real
    return false;
}

}  // namespace blackhole
