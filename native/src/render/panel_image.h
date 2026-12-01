#pragma once
// 0.100.3: a picture a panel draws with Dear ImGui (ImDrawList::AddImage), its pixels made by the panel when they change (the porkchop plot: one pixel a cell, up to
// 256 x 256). The window's Vulkan backend (render/vk_backend.cpp) keeps a few images on the GPU. The pixels are written to a buffer the GPU reads, and the copy into
// the image is recorded at the start of the next frame's commands. An image is written again only after every frame that drew it has finished.
#include <cstdint>

namespace render {

inline constexpr int kPanelImageSide = 256;   // the largest picture (w and h)

// The pixels (w x h, RGBA, 8 bits each, row 0 at the top) for this frame. Returns the texture for AddImage, or 0 (no Vulkan window, too large, or every image still
// drawn by a frame in flight): the caller draws its picture another way. The texture is valid for this frame only.
std::uint64_t panelImageNew(int w, int h, const std::uint32_t* rgba);
// The last picture again (nothing copied). 0 when there is none.
std::uint64_t panelImageAgain();

}  // namespace render
