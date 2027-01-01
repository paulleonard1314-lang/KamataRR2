#include "render/frontend/detail/scene_builder.h"

#include <cstring>
#include <type_traits>

#include "core/hash.h"

namespace kamata::render::detail {

MeshId SceneBuilder::addMesh(SceneMesh mesh) {
  scene_.meshes.push_back(std::move(mesh));
  return MeshId{static_cast<std::uint32_t>(scene_.meshes.size() - 1)};
}

MeshId SceneBuilder::sharedMesh(MeshId last) {
  if (static_cast<std::size_t>(last) + 1 != scene_.meshes.size()) return last;
  const SceneMesh& mesh = scene_.meshes.back();
  const auto bytesOf = [](const auto& list) { return list.size() * sizeof(list[0]); };
  static_assert(std::has_unique_object_representations_v<std::uint32_t> && sizeof(SceneVertex) == 15 * sizeof(float));   // (no padding: the vertices are compared as bytes)
  const std::uint64_t hash = core::lookupHash64(mesh.indices.data(), bytesOf(mesh.indices), core::lookupHash64(mesh.vertices.data(), bytesOf(mesh.vertices)));
  std::vector<MeshId>& bucket = sharedMeshes_[hash];
  for (const MeshId id : bucket) {
    const SceneMesh& seen = scene_.meshes[static_cast<std::size_t>(id)];
    if (seen.indices != mesh.indices || seen.vertices.size() != mesh.vertices.size() || std::memcmp(seen.vertices.data(), mesh.vertices.data(), bytesOf(mesh.vertices)) != 0) continue;
    scene_.meshes.pop_back();
    return id;
  }
  bucket.push_back(last);
  return last;
}

MaterialId SceneBuilder::addMaterial(const Material& material) {
  std::vector<MaterialId>& bucket = byHash_[hashMaterial(material)];
  for (const MaterialId id : bucket) {
    if (scene_.materials[static_cast<std::size_t>(id)] == material) return id;
  }
  scene_.materials.push_back(material);
  const MaterialId id{static_cast<std::uint32_t>(scene_.materials.size() - 1)};
  bucket.push_back(id);
  return id;
}

}  // namespace kamata::render::detail
