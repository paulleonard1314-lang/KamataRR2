#include "render/post/hdr_pass.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>

#include "render/pass_names.h"
#include "render/post/fullscreen.h"
#include "render/post/hdr_layout.h"
#include "rhi/error.h"

#include "g_hdr_bright_ps.h"
#include "g_hdr_display_ps.h"
#include "g_hdr_down_ps.h"
#include "g_hdr_output_ps.h"
#include "g_hdr_simulated_ps.h"
#include "g_hdr_up_ps.h"

namespace kamata::render {

namespace {

constexpr std::uint32_t kWords = 5;   // the shader's root constants
constexpr rhi::Layout kHdrLayout = rhi::makeLayout("hdr", /*graphics*/ true, {rhi::constantsParam(0, kWords)});

// How much each smaller picture of the glow counts against the one it is added to: over one, so that the glow is wide and leaves no edge round its light.
constexpr float kSpread = 1.3f;

void require(bool ok, const char* what) {
  if (!ok) rhi::fail(rhi::kLimitExceeded, what, __FILE__, __LINE__);
}

void drawInto(rhi::CommandList& cl, rhi::Pipeline& pipeline, std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h, std::uint32_t heapBase, std::uint32_t word, float value) {
  cl.bindLayout(kHdrLayout);
  cl.setPipeline(&pipeline);
  cl.setViewport({static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h)});
  cl.setScissor({static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), static_cast<std::int32_t>(x + w), static_cast<std::int32_t>(y + h)});
  std::uint32_t words[kWords] = {heapBase, word, x, y, 0};
  std::memcpy(&words[4], &value, sizeof value);
  cl.setConstants(0, words, kWords);
  cl.draw(3, 0);
}

}  // namespace

struct HdrPass::Impl {
  std::array<std::shared_ptr<rhi::Texture>, 2> pictures;
  std::shared_ptr<rhi::Texture> hud;
  std::array<std::shared_ptr<rhi::Texture>, HDR_GLOW_LEVELS> glow;
  std::shared_ptr<rhi::DescriptorSet> set;
  std::shared_ptr<rhi::Pipeline> bright, down, up, simulated, display;

  void recordGlow(rhi::CommandList& cl, unsigned which);
};

HdrPass::HdrPass(rhi::Device& device, const std::array<std::shared_ptr<rhi::Texture>, 2>& pictures, std::shared_ptr<rhi::Texture> hud) : impl_(std::make_unique<Impl>()) {
  Impl& m = *impl_;
  require(hud && pictures[0] && pictures[1], "hdr: a picture or the HUD target is missing");
  require(hud->desc().fmt == rhi::Format::RGBA8Unorm, "hdr: the HUD target is not RGBA8");
  for (const auto& picture : pictures) {
    require(picture->desc().fmt == rhi::Format::RGBA16F, "hdr: a picture is not RGBA16F");
    require(picture->width() == hud->width() && picture->height() == hud->height(), "hdr: a picture and the HUD target differ in size");
  }
  m.pictures = pictures;
  m.hud = std::move(hud);
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA16F;
  desc.w = m.hud->width();
  desc.h = m.hud->height();
  desc.usage = rhi::UseRenderTarget;
  desc.name = "hdr glow";
  for (auto& level : m.glow) {
    desc.w = std::max(1u, desc.w / 2);
    desc.h = std::max(1u, desc.h / 2);
    level = device.createTexture(desc);
  }
  m.set = device.createDescriptorSet(HDR_SLOT_GLOW + HDR_GLOW_LEVELS, "hdr");
  m.set->set(HDR_SLOT_PICTURE, m.pictures[0].get());
  m.set->set(HDR_SLOT_PICTURE + 1, m.pictures[1].get());
  m.set->set(HDR_SLOT_HUD, m.hud.get());
  for (std::uint32_t i = 0; i < HDR_GLOW_LEVELS; ++i) m.set->set(HDR_SLOT_GLOW + i, m.glow[i].get());

  const auto pipeline = [&](const char* name, const auto& code, bool overPrevious) {
    rhi::GraphicsDesc pipe = fullscreenPipeline(kHdrLayout, {name, rhi::ShaderStage::Pixel, code, sizeof code});
    pipe.colorFormats[0] = rhi::Format::RGBA16F;
    if (overPrevious) pipe.blend[0] = {true, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0xF};
    return device.graphicsPipeline(pipe);
  };
  m.bright = pipeline("hdr-bright-ps", g_hdr_bright_ps, false);
  m.down = pipeline("hdr-down-ps", g_hdr_down_ps, false);
  m.up = pipeline("hdr-up-ps", g_hdr_up_ps, true);
  m.simulated = device.graphicsPipeline(fullscreenPipeline(kHdrLayout, {"hdr-simulated-ps", rhi::ShaderStage::Pixel, g_hdr_simulated_ps, sizeof g_hdr_simulated_ps}));
  rhi::GraphicsDesc display = fullscreenPipeline(kHdrLayout, {"hdr-display-ps", rhi::ShaderStage::Pixel, g_hdr_display_ps, sizeof g_hdr_display_ps});
  display.colorFormats[1] = rhi::Format::RGBA16F;
  m.display = device.graphicsPipeline(display);
}

HdrPass::~HdrPass() = default;

void HdrPass::Impl::recordGlow(rhi::CommandList& cl, unsigned which) {
  const auto pass = [&](rhi::Pipeline& pipeline, std::uint32_t into, std::uint32_t slot, const rhi::Texture* from, float value) {
    rhi::Texture& target = *glow[into];
    cl.use(const_cast<rhi::Texture*>(from), rhi::UseShaderRead);
    cl.use(&target, rhi::UseRenderTarget);
    rhi::PassDesc desc;
    desc.colors[0] = {&target, rhi::PassDesc::Keep, {}};
    cl.beginPass(desc);
    drawInto(cl, pipeline, 0, 0, target.width(), target.height(), set->baseIndex(), slot, value);
    cl.endPass();
  };
  pass(*bright, 0, HDR_SLOT_PICTURE + which, pictures[which].get(), 0.0f);
  for (std::uint32_t i = 1; i < HDR_GLOW_LEVELS; ++i) pass(*down, i, HDR_SLOT_GLOW + i - 1, glow[i - 1].get(), 0.0f);
  for (std::uint32_t i = HDR_GLOW_LEVELS - 1; i > 0; --i) pass(*up, i - 1, HDR_SLOT_GLOW + i, glow[i].get(), kSpread);
  cl.use(glow[0].get(), rhi::UseShaderRead);
}

core::Status HdrPass::record(rhi::CommandList& cl, const rhi::Texture& picture, rhi::Texture& target, std::uint32_t x, std::uint32_t y, bool mirrored, HdrFrame* display) {
  Impl& m = *impl_;
  const unsigned which = &picture == m.pictures[0].get() ? 0u : (&picture == m.pictures[1].get() ? 1u : 2u);
  if (which == 2) return core::failed("hdr: the picture is not one this pass was made with");
  if (target.desc().fmt != rhi::Format::RGBA8Unorm) return core::failed("hdr: the target is not RGBA8");
  const std::uint32_t w = m.hud->width(), h = m.hud->height();
  if (x + w > target.width() || y + h > target.height()) return core::failed("hdr: the picture does not fit the target");
  if (display != nullptr && (&target != display->picture.get() || display->light->width() != target.width() || display->light->height() != target.height())) return core::failed("hdr: the target is not the display's picture");

  cl.beginScope(kComposePassName);
  m.recordGlow(cl, which);
  cl.use(m.pictures[which].get(), rhi::UseShaderRead);
  cl.use(m.hud.get(), rhi::UseShaderRead);
  cl.use(&target, rhi::UseRenderTarget);
  rhi::PassDesc pass;
  pass.colors[0] = {&target, rhi::PassDesc::Keep, {}};   // every pixel of the picture's part is written
  if (display != nullptr) {
    cl.use(display->light.get(), rhi::UseRenderTarget);
    pass.colors[1] = {display->light.get(), rhi::PassDesc::Keep, {}};
  }
  cl.beginPass(pass);
  drawInto(cl, display != nullptr ? *m.display : *m.simulated, x, y, w, h, m.set->baseIndex(), which | (mirrored ? HDR_FLAG_MIRRORED : 0u), display != nullptr ? display->headroom : 0.0f);
  cl.endPass();
  cl.endScope();
  if (display != nullptr) display->lit = true;
  return core::done();
}

struct HdrDisplay::Impl {
  explicit Impl(rhi::Device& d) : device(d) {}
  rhi::Device& device;
  HdrFrame frame;
  float white = 1.0f;   // the picture's white in units of 80 nits
  std::shared_ptr<rhi::DescriptorSet> set;
  std::shared_ptr<rhi::Pipeline> output;
};

HdrDisplay::HdrDisplay(rhi::Device& device, std::uint32_t width, std::uint32_t height, float whiteNits, float peakNits) : impl_(std::make_unique<Impl>(device)) {
  Impl& m = *impl_;
  require(whiteNits > 0.0f && peakNits > 0.0f, "hdr: the display's brightness is not a number over zero");
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA8Unorm;
  desc.w = width;
  desc.h = height;
  desc.usage = rhi::UseRenderTarget | rhi::UseCopySrc;
  desc.name = "hdr display picture";
  m.frame.picture = device.createTexture(desc);
  desc.fmt = rhi::Format::RGBA16F;
  desc.name = "hdr display light";
  m.frame.light = device.createTexture(desc);
  m.frame.headroom = std::clamp(peakNits / whiteNits, 1.25f, 12.0f);
  m.white = whiteNits / 80.0f;
  m.set = device.createDescriptorSet(HDR_SLOT_LIGHT + 1, "hdr display");
  m.set->set(HDR_SLOT_FINISHED, m.frame.picture.get());
  m.set->set(HDR_SLOT_LIGHT, m.frame.light.get());
  rhi::GraphicsDesc pipe = fullscreenPipeline(kHdrLayout, {"hdr-output-ps", rhi::ShaderStage::Pixel, g_hdr_output_ps, sizeof g_hdr_output_ps});
  pipe.colorFormats[0] = rhi::Format::RGBA16F;
  m.output = device.graphicsPipeline(pipe);
}

HdrDisplay::~HdrDisplay() = default;

HdrFrame& HdrDisplay::frame() { return impl_->frame; }

core::Status HdrDisplay::record(rhi::CommandList& cl, rhi::Texture& buffer) {
  Impl& m = *impl_;
  if (buffer.desc().fmt != rhi::Format::RGBA16F || buffer.width() != m.frame.picture->width() || buffer.height() != m.frame.picture->height()) return core::failed("hdr: the swap chain's buffer is not a float one of the picture's size");
  cl.use(m.frame.picture.get(), rhi::UseShaderRead);
  cl.use(m.frame.light.get(), rhi::UseShaderRead);
  cl.use(&buffer, rhi::UseRenderTarget);
  rhi::PassDesc pass;
  pass.colors[0] = {&buffer, rhi::PassDesc::Keep, {}};
  cl.beginPass(pass);
  drawInto(cl, *m.output, 0, 0, buffer.width(), buffer.height(), m.set->baseIndex(), m.frame.lit ? 1u : 0u, m.white);
  cl.endPass();
  m.frame.lit = false;
  return core::done();
}

void HdrDisplay::finish(rhi::Texture& buffer) {
  rhi::CommandList* cl = impl_->device.begin();
  const core::Status recorded = record(*cl, buffer);
  cl->use(&buffer, rhi::UsePresent);
  impl_->device.submit(cl);
  if (!recorded.ok()) rhi::fail(rhi::kLimitExceeded, recorded.error.c_str(), __FILE__, __LINE__);
}

}  // namespace kamata::render
