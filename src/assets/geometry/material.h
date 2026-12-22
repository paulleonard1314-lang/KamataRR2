#pragma once
// How a lifted mesh is to be drawn, as the game's model data states it, in native terms: the texture the draw samples, how it is
// filtered and wrapped, the blend, the alpha and depth tests. The data states them as writes to the registers of the original's
// graphics chip (docs/formats/COURSE_MODEL.md, 5); they are converted here, at load, and the registers are not kept: a Material
// holds named values and no register word (material_state.h makes them from the register writes).
#include <compare>
#include <cstdint>

#include "assets/geometry/texture_key.h"

namespace kamata::assets::geometry {

enum class TextureFunction : std::uint8_t { Modulate, Decal, Highlight, HighlightAlpha };

enum class MinFilter : std::uint8_t { Nearest, Linear, NearestMipNearest, NearestMipLinear, LinearMipNearest, LinearMipLinear };

struct Sampling {
  bool magnifyLinear = false;
  MinFilter minify = MinFilter::Nearest;
  std::uint8_t maxMipLevel = 0;
  bool lodFromBias = false;      // the level of detail is the fixed bias, not computed from the slope
  std::uint8_t lodShift = 0;
  float lodBias = 0.0f;
  bool automaticMipBase = false;  // the mip levels' addresses follow from the texture's own (not given by the stream)

  auto operator<=>(const Sampling&) const = default;
};

enum class WrapMode : std::uint8_t { Repeat, Clamp, RegionClamp, RegionRepeat };

struct Wrap {
  WrapMode u = WrapMode::Repeat;
  WrapMode v = WrapMode::Repeat;
  std::uint16_t minU = 0, maxU = 0, minV = 0, maxV = 0;  // the region, in texels, of the region modes

  auto operator<=>(const Wrap&) const = default;
};

enum class ColourSource : std::uint8_t { Source, Destination, Zero };
enum class AlphaSource : std::uint8_t { Source, Destination, Fixed };

// The blend equation ((a - b) * c + d), with 128 as 1.0 for the fixed alpha. Applies to a draw whose primitive says blended.
struct Blend {
  ColourSource a = ColourSource::Source;
  ColourSource b = ColourSource::Destination;
  AlphaSource c = AlphaSource::Source;
  ColourSource d = ColourSource::Destination;
  std::uint8_t fixedAlpha = 0;

  auto operator<=>(const Blend&) const = default;
};

enum class Compare : std::uint8_t { Never, Always, Less, LessEqual, Equal, GreaterEqual, Greater, NotEqual };
enum class AlphaFail : std::uint8_t { Keep, ColourOnly, DepthOnly, RgbOnly };
enum class DepthCompare : std::uint8_t { Never, Always, GreaterEqual, Greater };

struct AlphaTest {
  bool enabled = false;
  Compare function = Compare::Always;
  std::uint8_t reference = 0;
  AlphaFail onFail = AlphaFail::Keep;

  auto operator<=>(const AlphaTest&) const = default;
};

// RR2 project: the alpha test a mod car's tail lamps are given (never passes, writes the colour alone: the game's own test of its lamp blocks, with this reference, which no block of the
// game has). The car pass replaces a block's test with its own, which writes depth where the alpha is above 0x40; a draw with this test writes no depth in it (render/frontend/material.cpp).
inline constexpr std::uint8_t kNoDepthWriteReference = 0xD5;

struct DepthTest {
  bool enabled = false;
  DepthCompare function = DepthCompare::GreaterEqual;  // greater depth is nearer

  auto operator<=>(const DepthTest&) const = default;
};

struct DestinationAlphaTest {
  bool enabled = false;
  bool passWhenSet = false;

  auto operator<=>(const DestinationAlphaTest&) const = default;
};

struct Primitive {
  bool gouraud = false;
  bool textured = false;
  bool fogged = false;
  bool blended = false;
  bool antialiased = false;

  auto operator<=>(const Primitive&) const = default;
};

// RR2 project: how the repeats of a mod course's picture are broken up (untile.txt, assets/mod_course.h; render/execute/shaders/scene.hlsl `sampleSurface`). The zero word: they are not.
struct Untile {
  static constexpr std::uint32_t kAxisU = 1, kAxisV = 2, kStepsUShift = 4, kStepsVShift = 12, kMostSteps = 0xFF, kShadeShift = 24;   // the word's parts (UNTILE_* of render/execute/execute_layout.h)

  std::uint32_t word = 0;        // the axes the picture is moved along, the steps of a whole picture on each (0: any place), and the shade in percent
  std::uint32_t patchUnits = 0;  // the size of the noise that parts the patches, in the world's units (16 a metre)

  auto operator<=>(const Untile&) const = default;
};

struct Material {
  Primitive primitive;
  TextureKey texture;  // meaningful when primitive.textured
  TextureFunction function = TextureFunction::Modulate;
  bool textureHasAlpha = false;
  Sampling sampling;
  Wrap wrap;
  Blend blend;
  AlphaTest alphaTest;
  DepthTest depthTest;
  DestinationAlphaTest destinationAlpha;
  Untile untile;

  auto operator<=>(const Material&) const = default;
};

}  // namespace kamata::assets::geometry
