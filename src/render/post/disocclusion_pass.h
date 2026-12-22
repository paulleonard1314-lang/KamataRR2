#pragma once
// RR2 project: the pixels of the world that something nearer covered in the last picture, marked in the reactive mask before a vendor's resolve reads it. DLAA tells such pixels by their colour as well, and in a deep shade the road
// and the car that has just left it are nearly the same: pieces of the car stayed on the road beside it. Here they go by the depth: where a still surface was in the last picture (the camera's motion alone) and what stood there then.
// The own TAA does not need it (it holds the history inside the colours round the pixel), and its pictures are the hashed ones: they stay.
#include <memory>

#include "render/post/anti_aliasing.h"

namespace kamata::render {

// What takes a point of clip space over its w (x, y, depth, 1) by the unjittered `now` to the same place's in `last`, as a row times the matrix. In double precision inside: the world's coordinates are large and its steps small.
// All zero when `now` has no inverse.
core::Mat4 clipToLast(const core::Mat4& now, const core::Mat4& last);

class DisocclusionPass {
 public:
  // Two depth textures (R32F) of the targets' size. Throws rhi::Error for a device failure.
  DisocclusionPass(rhi::Device& device, const SceneTargets& targets);
  ~DisocclusionPass();
  DisocclusionPass(const DisocclusionPass&) = delete;
  DisocclusionPass& operator=(const DisocclusionPass&) = delete;

  // Raises the targets' reactive mask and keeps their depth for the next frame. Marks nothing where the plan's history is not valid. Outside a render pass; the depth is left in the shader-read state.
  void record(rhi::CommandList& cl, const TemporalFrame& frame);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
