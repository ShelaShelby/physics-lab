// Compute on the graphics card for the electron cloud (0.13 stage 2; 0.61.0: on Vulkan, render/vk_card.cpp makeVkGroupCompute): the colour group of every dot of a superposition or a cloud jump, worked out on the GPU.
// The per-dot, per-frame work of those two views (thinning each dot against its fixed random number, the phase of the superposed wave, its colour bin) used to be a loop on the CPU
// (AtomLab::superGroup, AtomLab::jumpGroups: they stay, as the reference and as the path where the card's program is not made). The amplitudes of every dot are stored on the GPU once
// (they are made when the dot is made); each frame the CPU sends the beat phase and the weights, a compute shader (shaders.h, kGroupsCS) writes one byte per dot, and the CPU reads
// that back and draws exactly as before (the dots are projected, put in their draw order and drawn by the code of stage 1).
// The types here have no graphics calls, so the atom code and its tests can use them.
#pragma once

#include <cstdint>

namespace render {

// What the superposition kernel needs each frame (AtomLab::superGpuParams makes it).
struct SuperGroupParams {
    float a = 1, b = 0;                 // the amplitudes of the two states (their shares are a^2 and b^2)
    float emRe = 1, emIm = 0;           // exp(-i theta), theta = the beat phase now
    int overlap = 0;                    // 1: the two states overlap, so there is no beat and every dot is shown
};
// What the jump kernel needs each frame (AtomLab::jumpGpuParams, 0.49.3): the shares of the old and the new level, and whether the colours are the phase wheel.
struct JumpGroupParams {
    float shareA = 1, shareB = 0;       // the odds an old dot (a new dot) is shown: 1 - share and share (AtomLab::jumpShareTo)
    int wheel = 1;                      // 1: Wheel (the phase bin), 0: Sign
};

// 0.114.0: what the Rabi kernel needs each frame (AtomLab::rabiGroupsGpu from atom::rabiDraw): the pure part a A + b e^(-i phi) B of weight r, and the mixed part's odds inc = (1 - r) / 2.
struct RabiGroupParams {
    float a = 1, b = 0;                 // the pure part's amplitudes
    float emRe = 1, emIm = 0;           // e^(-i phi)
    float r = 1, inc = 0;               // the pure part's weight |r| and the mixed part's odds (a dot below inc is grey: group 24)
};

// What the picture asks for. Vulkan's class implements it; a test can stand in for it.
class IGroupCompute {
public:
    virtual ~IGroupCompute() {}
    virtual bool ok() const = 0;                     // false: not on the card (the CPU path is used)
    // out[i] = the colour group of dot i (255 = not shown). amps: 4 floats a dot, the normalised amplitudes (A re, A im, B re, B im).
    // epoch changes whenever the array was made again; the dots in [dirtyLo, dirtyHi) were written since the last call (so only those are sent again).
    virtual bool superGroups(const float* amps, long count, std::uint64_t epoch, long dirtyLo, long dirtyHi, const SuperGroupParams& p, unsigned char* out) = 0;
    // out has 2 jn entries: the old dots, then the new ones. The jump's amplitudes are fixed once it is built, so they are sent once per epoch.
    virtual bool jumpGroups(const float* ampsA, const float* ampsB, long jn, std::uint64_t epoch, const JumpGroupParams& p, unsigned char* out) = 0;
    // 0.114.0: the Rabi mode's groups (the superposition's amplitudes, the same buffer and epoch rules): 255 not shown, 24 the mixed part's grey, else the phase bin. Not on the card: false.
    virtual bool rabiGroups(const float* amps, long count, std::uint64_t epoch, long dirtyLo, long dirtyHi, const RabiGroupParams& p, unsigned char* out) {
        (void)amps; (void)count; (void)epoch; (void)dirtyLo; (void)dirtyHi; (void)p; (void)out;
        return false;
    }
};

}  // namespace render
