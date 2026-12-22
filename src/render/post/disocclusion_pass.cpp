#include "render/post/disocclusion_pass.h"

#include <array>
#include <cmath>
#include <cstring>
#include <utility>

#include "render/pass_names.h"
#include "render/post/fullscreen.h"
#include "render/post/post_layout.h"

#include "g_disocclusion_ps.h"

namespace kamata::render {

namespace {

struct RootWords {
  std::uint32_t heapBase, width, height, historyRead;
  float jitters[4];
  float toLast[16];
};
constexpr std::uint32_t kRootWords = sizeof(RootWords) / 4;
constexpr std::uint32_t kNoHistory = 2;
constexpr rhi::Layout kLayout = rhi::makeLayout("disocclusion", /*graphics*/ true, {rhi::constantsParam(0, kRootWords)});

}  // namespace

core::Mat4 clipToLast(const core::Mat4& now, const core::Mat4& last) {
  // inverse(now) * last, the inverse by elimination with partial pivoting.
  const float* n = &now.row[0].x;
  const float* l = &last.row[0].x;
  double inverse[4][8] = {};
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) inverse[r][c] = static_cast<double>(n[r * 4 + c]);
    inverse[r][4 + r] = 1.0;
  }
  for (int col = 0; col < 4; ++col) {
    int pivot = col;
    for (int r = col + 1; r < 4; ++r) {
      if (std::fabs(inverse[r][col]) > std::fabs(inverse[pivot][col])) pivot = r;
    }
    if (!(std::fabs(inverse[pivot][col]) > 1e-300)) return core::Mat4{};
    std::swap(inverse[pivot], inverse[col]);
    const double scale = 1.0 / inverse[col][col];
    for (double& v : inverse[col]) v *= scale;
    for (int r = 0; r < 4; ++r) {
      if (r == col) continue;
      const double factor = inverse[r][col];
      for (int c = 0; c < 8; ++c) inverse[r][c] -= factor * inverse[col][c];
    }
  }
  core::Mat4 out;
  float* o = &out.row[0].x;
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) {
      double sum = 0.0;
      for (int k = 0; k < 4; ++k) sum += inverse[r][4 + k] * static_cast<double>(l[k * 4 + c]);
      o[r * 4 + c] = static_cast<float>(sum);
    }
  }
  return out;
}

struct DisocclusionPass::Impl {
  SceneTargets targets;
  std::array<std::shared_ptr<rhi::Texture>, 2> depths;
  std::shared_ptr<rhi::DescriptorSet> set;
  std::shared_ptr<rhi::Pipeline> pipeline;
  unsigned latest = 0;      // the texture the last record wrote
  bool written = false;
  float jitter[2] = {};     // of the last record, in pixels
};

DisocclusionPass::DisocclusionPass(rhi::Device& device, const SceneTargets& targets) : impl_(std::make_unique<Impl>()) {
  Impl& m = *impl_;
  m.targets = targets;
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::R32F;
  desc.w = targets.width;
  desc.h = targets.height;
  desc.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
  desc.name = "last depth 0";
  m.depths[0] = device.createTexture(desc);
  desc.name = "last depth 1";
  m.depths[1] = device.createTexture(desc);
  m.set = device.createDescriptorSet(DISOCCLUSION_SLOT_HISTORY + 2, "disocclusion");
  m.set->set(DISOCCLUSION_SLOT_DEPTH, targets.depth.get());
  m.set->set(DISOCCLUSION_SLOT_MOTION, targets.motion.get());
  m.set->set(DISOCCLUSION_SLOT_HISTORY, m.depths[0].get());
  m.set->set(DISOCCLUSION_SLOT_HISTORY + 1, m.depths[1].get());
  rhi::GraphicsDesc pipe = fullscreenPipeline(kLayout, {"disocclusion-ps", rhi::ShaderStage::Pixel, g_disocclusion_ps, sizeof g_disocclusion_ps});
  pipe.colorFormats[0] = targets.reactive->desc().fmt;
  pipe.colorFormats[1] = rhi::Format::R32F;
  // The mask gets the shader's 1 added (it saturates: what the scene marked stays marked); the depth is written as it is.
  pipe.blend[0] = {true, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x1};
  m.pipeline = device.graphicsPipeline(pipe);
}

DisocclusionPass::~DisocclusionPass() = default;

void DisocclusionPass::record(rhi::CommandList& cl, const TemporalFrame& frame) {
  Impl& m = *impl_;
  const TaaConstants& c = frame.plan.constants;
  const unsigned write = 1 - m.latest;
  RootWords words{};
  words.heapBase = m.set->baseIndex();
  words.width = m.targets.width;
  words.height = m.targets.height;
  words.historyRead = m.written && c.historyValid != 0 ? m.latest : kNoHistory;
  words.jitters[0] = c.jitterX;
  words.jitters[1] = c.jitterY;
  words.jitters[2] = m.jitter[0];
  words.jitters[3] = m.jitter[1];
  const core::Mat4 toLast = clipToLast(frame.unjitteredViewProjection, frame.previousUnjitteredViewProjection);
  std::memcpy(words.toLast, &toLast.row[0].x, sizeof words.toLast);
  cl.beginScope(kAntiAliasingPassName);
  cl.use(m.targets.depth.get(), rhi::UseShaderRead);
  cl.use(m.targets.motion.get(), rhi::UseShaderRead);
  cl.use(m.depths[m.latest].get(), rhi::UseShaderRead);
  cl.use(m.depths[write].get(), rhi::UseRenderTarget);
  cl.use(m.targets.reactive.get(), rhi::UseRenderTarget);
  rhi::PassDesc pass;
  pass.colors[0] = {m.targets.reactive.get(), rhi::PassDesc::Keep, {}};
  pass.colors[1] = {m.depths[write].get(), rhi::PassDesc::Keep, {}};   // every pixel is written
  cl.beginPass(pass);
  cl.bindLayout(kLayout);
  cl.setPipeline(m.pipeline.get());
  cl.setViewport({0.0f, 0.0f, static_cast<float>(m.targets.width), static_cast<float>(m.targets.height)});
  cl.setScissor({0, 0, static_cast<std::int32_t>(m.targets.width), static_cast<std::int32_t>(m.targets.height)});
  cl.setConstants(0, &words, kRootWords);
  cl.draw(3, 0);
  cl.endPass();
  cl.endScope();
  m.latest = write;
  m.written = true;
  m.jitter[0] = c.jitterX;
  m.jitter[1] = c.jitterY;
}

}  // namespace kamata::render
