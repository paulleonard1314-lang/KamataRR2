#pragma once
// HDR (RR2 project; kamata.ini `hdr`, `Hdr`): the composition of a scene's picture in place of `ComposePass`, which stays what it is for `Hdr::Off`.
//   Simulated: for any display. A glow round what is near white or over it, the shadows of dark surroundings lifted a little, and the lights bent towards white where the plain composition cuts them.
//   Display: for a display that Windows drives in HDR. Every pass goes on drawing its RGBA8 picture, into `HdrDisplay::picture` instead of the swap chain's buffer; the scene's light over white goes to a second texture,
//   and `HdrDisplay::finish` writes both into the swap chain's float buffer (scRGB), the picture's white at the brightness the player chose.
// The HUD keeps its own colours in both.
#include <array>
#include <cstdint>
#include <memory>

#include "core/status.h"
#include "rhi/gpu.h"

namespace kamata::render {

// What the frame's passes draw into on an HDR display.
struct HdrFrame {
  std::shared_ptr<rhi::Texture> picture;   // RGBA8: the finished picture, as on any display
  std::shared_ptr<rhi::Texture> light;     // RGBA16F: the scene's light over it (hdr.hlsl, `DisplayOut`)
  bool lit = false;                        // a scene was composed into this frame: `light` is of it
  float headroom = 1.0f;                   // the display's brightest over the picture's white
};

class HdrPass {
 public:
  // As `ComposePass`: the two RGBA16F pictures the resolve may give and the HUD target, all of one size. Throws rhi::Error.
  HdrPass(rhi::Device& device, const std::array<std::shared_ptr<rhi::Texture>, 2>& pictures, std::shared_ptr<rhi::Texture> hud);
  ~HdrPass();
  HdrPass(const HdrPass&) = delete;
  HdrPass& operator=(const HdrPass&) = delete;

  // `ComposePass::record`, simulated (`display` null) or for an HDR display (`target` is then `display->picture`). Opens the composition's scope.
  core::Status record(rhi::CommandList& cl, const rhi::Texture& picture, rhi::Texture& target, std::uint32_t x, std::uint32_t y, bool mirrored, HdrFrame* display);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

class HdrDisplay {
 public:
  // `whiteNits`: how bright the picture's white is shown; `peakNits`: the display's brightest. Throws rhi::Error.
  HdrDisplay(rhi::Device& device, std::uint32_t width, std::uint32_t height, float whiteNits, float peakNits);
  ~HdrDisplay();
  HdrDisplay(const HdrDisplay&) = delete;
  HdrDisplay& operator=(const HdrDisplay&) = delete;

  HdrFrame& frame();
  // Appends the frame's last pass to `cl`: the picture and its light into `buffer` (RGBA16F, the frame's size). The next frame starts unlit.
  core::Status record(rhi::CommandList& cl, rhi::Texture& buffer);
  // The same in a list of its own, submitted, with the buffer left for the present. Throws rhi::Error.
  void finish(rhi::Texture& buffer);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
