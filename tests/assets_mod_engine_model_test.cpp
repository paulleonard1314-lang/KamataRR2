// RR2 project: the read of a mod car's menu engine (`mods/engine_models/<name>.kem`, assets/mod_engine_model.h) over bytes made here: the picture's chunks, one part's mesh and strength, and the files
// it refuses. With paths as arguments it reads those files too.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <vector>

#include "assets/mod_engine_model.h"
#include "check.h"

using namespace kamata;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

void put32(Bytes& out, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

void putFloat(Bytes& out, float v) {
  std::uint32_t word = 0;
  std::memcpy(&word, &v, 4);
  put32(out, word);
}

// Every kind of chunk: a colour (10, 20, 30), a small step to (11, 20, 28), a step off green's to (22, 30, 38), the last again twice, a colour with alpha, and the first by its place in the table.
const Bytes kChunks = {0xFE, 10, 20, 30, 0x40 | 3 << 4 | 2 << 2 | 0, 0x80 | 42, 9 << 4 | 8, 0xC1, 0xFF, 1, 2, 3, 4, (10 * 3 + 20 * 5 + 30 * 7 + 255 * 11) % 64};

struct Shape {
  std::uint32_t width = 7, height = 1, parts = 1, strength = 0x40, vertices = 3, lastIndex = 2;
  float x = 1.0f;
  Bytes chunks = kChunks;
};

Bytes fileOf(const Shape& shape) {
  Bytes file = {'K', 'E', 'M', '1'};
  put32(file, shape.width);
  put32(file, shape.height);
  put32(file, static_cast<std::uint32_t>(shape.chunks.size()));
  file.insert(file.end(), shape.chunks.begin(), shape.chunks.end());
  put32(file, shape.parts);
  put32(file, shape.strength);
  put32(file, shape.vertices);
  put32(file, 3);
  for (std::uint32_t v = 0; v < shape.vertices; ++v) {
    for (const float number : {shape.x, 2.0f, static_cast<float>(v), 0.0f, -1.0f, 0.0f, 0.25f, 0.75f}) putFloat(file, number);
  }
  for (const std::uint32_t index : {0u, 1u, shape.lastIndex}) put32(file, index);
  return file;
}

void readsAFile() {
  const auto model = assets::readModEngineModel(fileOf({}));
  CHECK(model.ok());
  if (!model.ok()) return;
  CHECK(model.value.base == assets::MenuModelBase::Unset);
  CHECK(model.value.parts.size() == 1);
  const assets::geometry::CarPart& part = model.value.parts[0];
  CHECK(part.reflectionStrength == 0x40);
  CHECK(part.mesh.vertices.size() == 3 && part.mesh.indices.size() == 3 && part.mesh.ranges.size() == 1);
  CHECK(part.mesh.vertices[2].position[2] == 2.0f && part.mesh.vertices[2].normal[1] == -1.0f && part.mesh.vertices[2].uv[1] == 0.75f && part.mesh.vertices[2].colour[3] == 1.0f);
  CHECK(assets::geometry::hasEnvironmentPass(part.mesh.ranges[0].blockType) && !assets::geometry::takesTableColour(part.mesh.ranges[0].blockType));
  const assets::RenderTexture* picture = model.value.textures.find(part.mesh.ranges[0].draw.material.texture);
  CHECK(picture != nullptr && picture->width == 7 && picture->height == 1 && picture->levels.size() == 1);
  if (picture == nullptr) return;
  const std::vector<std::uint32_t> want = {0xFF1E140A, 0xFF1C140B, 0xFF261E16, 0xFF261E16, 0xFF261E16, 0x04030201, 0xFF1E140A};
  CHECK(picture->levels[0] == want);
}

void refusals() {
  const auto refused = [](const Bytes& file) { return !assets::readModEngineModel(file).ok(); };
  CHECK(refused({}));
  const Bytes good = fileOf({});
  for (std::size_t size = 0; size < good.size(); ++size) CHECK(refused(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size))));   // every cut
  Bytes longer = good;
  longer.push_back(0);
  CHECK(refused(longer));
  Bytes other = good;
  other[3] = '2';
  CHECK(refused(other));
  CHECK(refused(fileOf({.width = 0})));
  CHECK(refused(fileOf({.width = 6})));      // more texels than the picture has
  CHECK(refused(fileOf({.width = 8})));      // fewer
  CHECK(refused(fileOf({.width = 5000})));
  CHECK(refused(fileOf({.parts = 0})));
  CHECK(refused(fileOf({.parts = 1000})));
  CHECK(refused(fileOf({.strength = 0x81})));
  CHECK(refused(fileOf({.lastIndex = 3})));  // a vertex it lacks
  CHECK(refused(fileOf({.x = std::numeric_limits<float>::quiet_NaN()})));
}

void numbers() {
  assets::clearModEngineModels();
  CHECK(!assets::modMenuEngine(assets::kFirstModMenuEngine).ok());
  CHECK(!assets::modMenuEngine(3).ok());
  CHECK(assets::modMenuEngineOfRow(2, 77) == 77);   // a row of the game's keeps its engine
  CHECK(assets::loadModEngineModel("no_such_folder", "none") == -1);
}

}  // namespace

int main(int argc, char** argv) {
  readsAFile();
  refusals();
  numbers();
  for (int i = 1; i < argc; ++i) {
    std::ifstream in(argv[i], std::ios::binary);
    const Bytes file((std::istreambuf_iterator<char>(in)), {});
    const auto model = assets::readModEngineModel(file);
    CHECK(model.ok());
    std::size_t triangles = 0;
    for (const auto& part : model.value.parts) triangles += part.mesh.indices.size() / 3;
    std::printf("%s: %s%zu parts, %zu triangles\n", argv[i], model.error.c_str(), model.value.parts.size(), triangles);
  }
  return g_failures == 0 ? 0 : 1;
}
