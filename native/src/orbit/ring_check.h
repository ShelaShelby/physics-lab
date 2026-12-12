// 0.64.0: Saturn's rings on the graphics card (Vulkan; render/ring_card.h, render/shaders.h kRingsFS), made and checked step by step within their own guard
// (app/gpu_guard.h gpuVkRingsGuard), the pattern of the Atom Lab's card programs (atom/atom_card_paths.h): from the Orbit Lab's first frames (ringsFrame, 0.111.0;
// until then once the rings were on screen: the processor drew them meanwhile, 0.3 s a frame close up); then a step a frame, each logged with its time and guarded by a marker: the pipelines (the drawing's and the probe's), the check against the
// processor (it must pass, or the processor's triangles are kept and Settings, Performance says why), the first full use (3 frames drawn by the card).
// A step that does not finish within 10 s switches it off.
//
// THE CHECK (limits written before any card's result was looked at): three views (the orbit.saturn set-up's kind of view, the rings almost edge-on, the
// planet's shadow across the rings; 0.75.0: a fourth, the 3D pinhole camera 1.5 radii from the middle and 4 degrees above the ring plane, the rings' near
// part cut at the near plane, with the same limit, written before its result was looked at), each a 400 x 250 picture of one sample per pixel (multisampling off): the processor's triangles (orbit/ring_draw.h,
// rasterised here at the pixel centres and blended over black in linear light (0.98.0), back half then front half) against the card's function at the same pixel centres (the
// probe), 8-bit values. A view passes when at most 1 % of its ring pixels (a pixel either side covers) differ by more than 8 levels in a channel.
#pragma once

#include <string>
#include <vector>

#include "orbit/ring_bands.h"
#include "orbit/ring_draw.h"
#include "render/renderer2d.h"

namespace orbit {


// the processor's picture of one ring system over black (both halves), w x h pixels of one sample, RGB 0..1 (3 floats a pixel, rows from the top); and
// the card's from its probe's answers (4 floats a pixel for the back half, then the front half). Shared by the start-up check and the tests.
// 0.98.0: both in linear light (orbit/ring_light.h: E + (1 - alpha) I_bg), encoded once; bg: the sRGB colour behind the rings (nullptr: black). The probe's
// answers are the light (linear) and the blocked share.
void ringPictureCpu(const RingFrame& f, const std::vector<RingBand>& bands, int w, int h, std::vector<float>& rgb, const float* bg = nullptr);
void ringPictureCard(const std::vector<float>& back, const std::vector<float>& front, int w, int h, std::vector<float>& rgb, const float* bg = nullptr);
struct RingCompare { long ringPixels = 0, over8 = 0; int worst = 0; bool ok() const { return ringPixels > 0 && over8 * 100 <= ringPixels; } };
RingCompare compareRingPictures(const std::vector<float>& cpu, const std::vector<float>& card, int w, int h);
// the check's four views (a picture of w x h points)
struct RingCheckView { const char* name; RingFrame f; std::vector<RingBand> bands; };
std::vector<RingCheckView> ringCheckViews(int w, int h);
// what the card is given for one half
render::RingsDraw ringsDraw(const RingFrame& f, const std::vector<RingBand>& bands, bool back, double W, double H);

// 0.111.0: once a frame, before the labs draw: the start-up's next step, so it is done before you get to Saturn
void ringsFrame(render::Renderer2D& R, bool orbitLab);
// once per frame where Saturn's rings are drawn (both halves call it; it moves on once a frame): true when this half was given to the card
bool drawRingsOnCard(render::Renderer2D& R, const RingFrame& f, const std::vector<RingBand>& bands, bool back, double W, double H, double lightK = 1.0);   // 0.85.0: lightK the sunlight factor
// 1 the card (its check passed), 0 not decided yet, -1 the processor; one line for the benchmark and Settings
int ringCardState();
std::string ringCardPathText(bool vulkan);

}  // namespace orbit
