#include "collider_card.h"

#include <cstdio>

#include "shaders.h"

namespace render {

std::string colliderShaderId() {
    unsigned long long h = 1469598103934665603ULL;                  // FNV-1a, 64 bit (as render/porkchop_card.cpp)
    for (const char* c = kColliderCS; *c; c++) { h ^= static_cast<unsigned char>(*c); h *= 1099511628211ULL; }
    char b[48];
    std::snprintf(b, sizeof b, "collider %016llx", h);
    return b;
}

}  // namespace render
