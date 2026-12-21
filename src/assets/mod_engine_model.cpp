#include "assets/mod_engine_model.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>
#include <vector>

#include "assets/mod_car.h"

namespace kamata::assets {

namespace {

constexpr std::uint32_t kLargestSide = 4096, kMostParts = 64, kMostVertices = 1'000'000, kMostIndices = 3'000'000;
constexpr std::size_t kVertexBytes = 32;
constexpr std::uint8_t kBlockType = 9;   // the block type of every range of the game's menu engines: a normal and a texture coordinate, drawn again with the environment map

struct ModEngineModel {
  std::string name;
  std::vector<std::uint8_t> file;
};
std::vector<ModEngineModel> g_models;

class ByteReader {
 public:
  explicit ByteReader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
  template <class T>
  T get() {
    T value{};
    if (!holds(sizeof(T))) {
      ok_ = false;
      return value;
    }
    std::memcpy(&value, bytes_.data() + at_, sizeof(T));
    at_ += sizeof(T);
    return value;
  }
  std::span<const std::uint8_t> take(std::size_t count) {
    if (!holds(count)) {
      ok_ = false;
      return {};
    }
    const auto out = bytes_.subspan(at_, count);
    at_ += count;
    return out;
  }
  bool holds(std::size_t count) const { return ok_ && count <= bytes_.size() - at_; }
  bool atEnd() const { return at_ == bytes_.size(); }
  bool ok() const { return ok_; }

 private:
  std::span<const std::uint8_t> bytes_;
  std::size_t at_ = 0;
  bool ok_ = true;
};

struct Texel {
  std::uint8_t r = 0, g = 0, b = 0, a = 0;
  std::uint32_t word() const { return r | std::uint32_t{g} << 8 | std::uint32_t{b} << 16 | std::uint32_t{a} << 24; }
  std::size_t slot() const { return (r * 3u + g * 5u + b * 7u + a * 11u) % 64u; }
};

// The texels of a QOI picture's chunks (the format's rules: qoiformat.org), as RenderTexture holds them. Empty when the chunks do not make exactly `count` texels.
std::vector<std::uint32_t> qoiTexels(std::span<const std::uint8_t> chunks, std::size_t count) {
  std::vector<std::uint32_t> out;
  out.reserve(count);
  std::array<Texel, 64> seen{};
  Texel now{0, 0, 0, 255};
  ByteReader in(chunks);
  while (out.size() < count) {
    const std::uint8_t tag = in.get<std::uint8_t>();
    std::size_t run = 1;
    if (tag >= 0xFE) {   // the colour, with its alpha after 0xFF
      now.r = in.get<std::uint8_t>();
      now.g = in.get<std::uint8_t>();
      now.b = in.get<std::uint8_t>();
      if (tag == 0xFF) now.a = in.get<std::uint8_t>();
    } else if (tag >> 6 == 0) {   // a colour seen before
      now = seen[tag & 0x3F];
    } else if (tag >> 6 == 1) {   // a step of -2 to 1 a channel
      now.r = static_cast<std::uint8_t>(now.r + (tag >> 4 & 3) - 2);
      now.g = static_cast<std::uint8_t>(now.g + (tag >> 2 & 3) - 2);
      now.b = static_cast<std::uint8_t>(now.b + (tag & 3) - 2);
    } else if (tag >> 6 == 2) {   // green's step, and red's and blue's off it
      const std::uint8_t others = in.get<std::uint8_t>();
      const int green = (tag & 0x3F) - 32;
      now.r = static_cast<std::uint8_t>(now.r + green - 8 + (others >> 4));
      now.g = static_cast<std::uint8_t>(now.g + green);
      now.b = static_cast<std::uint8_t>(now.b + green - 8 + (others & 15));
    } else {   // the last colour again
      run = static_cast<std::size_t>(tag & 0x3F) + 1;
    }
    if (!in.ok() || run > count - out.size()) return {};
    seen[now.slot()] = now;
    out.insert(out.end(), run, now.word());
  }
  if (!in.atEnd()) out.clear();
  return out;
}

// The one material of an engine's parts, as the game's own engines' (docs/formats/MENU_ENGINE.md): a gouraud, textured, blended surface that its picture's colour modulates. The key names the engine's
// one picture among the model's own textures.
geometry::Material engineMaterial() {
  geometry::Material material;
  material.primitive.gouraud = material.primitive.textured = material.primitive.fogged = material.primitive.blended = true;
  material.textureHasAlpha = true;
  material.texture.base = 0;
  material.sampling.magnifyLinear = true;
  material.sampling.minify = geometry::MinFilter::Linear;
  return material;
}

// One part's mesh. Fails with what is wrong with it.
core::Outcome<geometry::CarPart> readPart(ByteReader& in) {
  using Result = core::Outcome<geometry::CarPart>;
  const std::uint32_t strength = in.get<std::uint32_t>(), vertices = in.get<std::uint32_t>(), indices = in.get<std::uint32_t>();
  if (!in.ok() || strength > 0x80 || vertices > kMostVertices || indices > kMostIndices || indices % 3 != 0 || !in.holds(vertices * kVertexBytes + std::size_t{indices} * 4)) return Result::failure("is damaged");
  geometry::CarPart part;
  part.reflectionStrength = static_cast<std::uint8_t>(strength);
  part.mesh.vertices.resize(vertices);
  bool finite = true;
  const auto number = [&](float& out) {
    out = in.get<float>();
    finite = finite && std::isfinite(out);
  };
  for (geometry::CarVertex& vertex : part.mesh.vertices) {
    for (float& c : vertex.position) number(c);
    for (float& c : vertex.normal) number(c);
    for (float& c : vertex.colour) c = 1.0f;
    for (float& c : vertex.uv) number(c);
  }
  if (!finite) return Result::failure("holds a number that is not finite");
  part.mesh.indices.resize(indices);
  for (std::uint32_t& index : part.mesh.indices) {
    index = in.get<std::uint32_t>();
    if (index >= vertices) return Result::failure("names a vertex it lacks");
  }
  part.mesh.ranges.push_back({{0, indices, engineMaterial()}, kBlockType});
  return Result::success(std::move(part));
}

}  // namespace

core::Outcome<RenderMenuModel> readModEngineModel(std::span<const std::uint8_t> file) {
  using Result = core::Outcome<RenderMenuModel>;
  ByteReader in(file);
  const auto tag = in.take(4);
  if (!in.ok() || std::memcmp(tag.data(), "KEM1", 4) != 0) return Result::failure("not a KEM1 file");
  const std::uint32_t width = in.get<std::uint32_t>(), height = in.get<std::uint32_t>();
  const auto chunks = in.take(in.get<std::uint32_t>());
  if (!in.ok() || width == 0 || height == 0 || width > kLargestSide || height > kLargestSide) return Result::failure("its picture is damaged");
  RenderTexture picture;
  picture.width = width;
  picture.height = height;
  picture.levels.push_back(qoiTexels(chunks, std::size_t{width} * height));
  if (picture.levels[0].empty()) return Result::failure("its picture is damaged");
  RenderMenuModel model;
  model.textures.add(engineMaterial().texture, std::move(picture));
  const std::uint32_t parts = in.get<std::uint32_t>();
  if (!in.ok() || parts == 0 || parts > kMostParts) return Result::failure("its count of parts is damaged");
  for (std::uint32_t i = 0; i < parts; ++i) {
    auto part = readPart(in);
    if (!part.ok()) return Result::failure("part " + std::to_string(i) + " " + part.error);
    if (!part.value.mesh.indices.empty()) model.parts.push_back(std::move(part.value));
  }
  if (!in.atEnd()) return Result::failure("bytes follow its last part");
  if (model.parts.empty()) return Result::failure("it draws nothing");
  return Result::success(std::move(model));
}

std::int32_t loadModEngineModel(const std::filesystem::path& modsFolder, const std::string& name) {
  for (std::size_t k = 0; k < g_models.size(); ++k)
    if (g_models[k].name == name) return static_cast<std::int32_t>(k);
  std::ifstream in(modsFolder / "engine_models" / (name + ".kem"), std::ios::binary);
  std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), {});
  if (const auto model = readModEngineModel(file); !model.ok()) {
    std::fprintf(stderr, "kamata: mod engine model %s: %s; the car keeps its base car's engine\n", name.c_str(), model.error.c_str());
    return -1;
  }
  g_models.push_back({name, std::move(file)});
  return static_cast<std::int32_t>(g_models.size() - 1);
}

void clearModEngineModels() { g_models.clear(); }

core::Outcome<RenderMenuModel> modMenuEngine(std::uint32_t engine) {
  if (engine < kFirstModMenuEngine || engine - kFirstModMenuEngine >= g_models.size()) return core::Outcome<RenderMenuModel>::failure("no mod engine model has the number " + std::to_string(engine));
  return readModEngineModel(g_models[engine - kFirstModMenuEngine].file);
}

std::uint32_t modMenuEngineOfRow(std::int32_t row, std::uint32_t otherwise) {
  const ModCarPack* pack = modCarOfRow(row);
  return pack != nullptr && pack->engineModel >= 0 ? kFirstModMenuEngine + static_cast<std::uint32_t>(pack->engineModel) : otherwise;
}

}  // namespace kamata::assets
