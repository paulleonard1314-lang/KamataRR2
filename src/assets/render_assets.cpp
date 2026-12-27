#include "assets/render_assets.h"

#include <algorithm>
#include <cstdio>
#include <limits>
#include <optional>
#include <cmath>
#include <set>
#include <string>

#include "assets/course_pack.h"
#include "assets/geometry/car_draw_parts.h"
#include "assets/geometry/course_redraw_texture.h"
#include "assets/geometry/course_texture_requests.h"
#include "assets/geometry/units.h"
#include "assets/mod_car.h"
#include "assets/mod_course.h"
#include "assets/mod_trails.h"
#include "assets/render_assets_build.h"
#include "assets/texture/course_texture_variant_maker.h"
#include "assets/scenery_models.h"
#include "assets/scenery_pack.h"
#include "assets/texture/car_chain_bundle.h"
#include "assets/texture/car_lod_chains.h"
#include "assets/texture/chain_file_picture.h"
#include "assets/texture/car_section_stream.h"
#include "assets/texture/car_texture_readback.h"
#include "core/fixed_split.h"
#include "core/hash.h"
#include "core/rotation.h"
#include "assets/texture/cpu_texture.h"
#include "assets/texture/reflection_sources.h"
#include "assets/effect_words.h"
#include "assets/texture/smoke_pictures.h"
#include "assets/texture/course_textures.h"
#include "assets/texture/texture_rect.h"

namespace kamata::assets {
namespace {

core::Outcome<RenderAssets> failure(const std::string& part, const std::string& why) { return core::Outcome<RenderAssets>::failure(part + ": " + why); }

// The two tables of three points the car draw projects to choose a wheel's part (docs/formats/CAR_PAINT.md 6): a table is three vectors of four floats, the tables 0x30 apart. The
// tables are mirror images across x, which is checked, so a release row that names something else is refused.
core::Outcome<WheelFacingPoints> readWheelFacingPoints(const ExecutableImage& image, const ReleaseInfo& release) {
  constexpr std::uint32_t kTableBytes = 0x30, kPointBytes = 0x10;
  ImageReader reader(image);
  WheelFacingPoints out;
  for (std::uint32_t table = 0; table < 2; ++table) {
    for (std::uint32_t point = 0; point < 3; ++point) {
      for (std::uint32_t axis = 0; axis < 3; ++axis) out.points[table][point][axis] = reader.f32(release.wheelFacing.pointTable + kTableBytes * table + kPointBytes * point + 4 * axis);
    }
  }
  if (!reader.status().ok()) return core::Outcome<WheelFacingPoints>::failure(reader.status().error);
  for (std::size_t point = 0; point < 3; ++point) {
    const auto& a = out.points[0][point];
    const auto& b = out.points[1][point];
    const bool finite = std::isfinite(a[0]) && std::isfinite(a[1]) && std::isfinite(a[2]) && std::isfinite(b[0]);
    if (!finite || a[0] != -b[0] || a[1] != b[1] || a[2] != b[2]) return core::Outcome<WheelFacingPoints>::failure("point " + std::to_string(point) + " of the two tables is not a mirror image across x");
  }
  return core::Outcome<WheelFacingPoints>::success(out);
}


RenderTexture expandCarTexture(const CpuTexture& texture) {
  RenderTexture out;
  out.width = texture.width;
  out.height = texture.height;
  auto rgba = toColours(texture);
  for (auto& word : rgba) word = expandGameColour(word);
  out.levels.push_back(std::move(rgba));
  return out;
}

using TextureIndexByHash = std::map<std::uint64_t, std::vector<std::uint32_t>>;

// The index of `texture` in `pool`, a pool of distinct pictures, adding it when no equal picture is there.
std::uint32_t internCarTexture(std::vector<RenderTexture>& pool, TextureIndexByHash& byHash, RenderTexture texture) {
  const std::uint32_t size[2] = {texture.width, texture.height};
  // Only candidates are found by the hash (equality is checked in full below), so the fast in-process one will do.
  std::uint64_t hash = core::lookupHash64(size, sizeof size);
  hash = core::lookupHash64(texture.levels[0].data(), texture.levels[0].size() * sizeof(std::uint32_t), hash);
  for (const std::uint32_t at : byHash[hash]) {
    const RenderTexture& seen = pool[at];
    if (seen.width == texture.width && seen.height == texture.height && seen.levels == texture.levels) return at;
  }
  pool.push_back(std::move(texture));
  byHash[hash].push_back(static_cast<std::uint32_t>(pool.size() - 1));
  return static_cast<std::uint32_t>(pool.size() - 1);
}

// The pictures one car made, each once, by their own numbers, which the join into the race's pool renumbers (cars are made side by side and joined in the race's order,
// so the pool's order is the same for every number of threads).
struct CarPictures {
  std::vector<RenderTexture> textures;
  TextureIndexByHash byHash;
};

void addMaterials(MaterialTable& table, const geometry::PassGeometry& pass) {
  for (const geometry::DrawRange& range : pass.mesh.ranges) table.rowOf(range.material);
  for (const geometry::BillboardBatch& batch : pass.billboards) table.rowOf(batch.material);
  for (const geometry::SpriteInstance& sprite : pass.sprites) table.rowOf(sprite.material);
}

void addMaterials(MaterialTable& table, const std::vector<geometry::CarPart>& parts) {
  for (const geometry::CarPart& part : parts) {
    for (const geometry::CarRange& range : part.mesh.ranges) table.rowOf(range.draw.material);
  }
}

// The course's geometry and props, and the textures all of them draw with (the course's own chain plays them all).
core::Status liftRenderCourse(GameFiles& game, std::size_t courseEntryIndex, unsigned threads, RenderAssets& assets) {
  const ReleaseInfo& release = game.release();
  const GeometryRelease& geometry = release.geometry;
  const auto courseFile = game.archive().readUnpacked(geometry.courseEntries[courseEntryIndex]);
  if (!courseFile.ok()) return core::failed("the course file: " + courseFile.error);
  const geometry::FileView courseView = geometry::FileView::stored(courseFile.value);
  auto course = geometry::liftCourse(courseView, threads);
  if (!course.ok()) return core::failed("the course geometry: " + course.error);
  assets.course.geometry = std::move(course.value);
  const auto propsFile = game.archive().readUnpacked(geometry.firstPropsEntry + courseEntryIndex);
  if (!propsFile.ok()) return core::failed("the props file: " + propsFile.error);
  auto props = geometry::liftCourseProps(geometry::FileView::stored(propsFile.value));
  if (!props.ok()) return core::failed("the props: " + props.error);
  assets.course.props = std::move(props.value);

  const auto redraw = geometry::readRedrawTexture(game.files(), release, geometry::RedrawSite::Race);
  if (!redraw.ok()) return core::failed("the redraw texture: " + redraw.error);
  const auto requested = geometry::raceTextureRequests(assets.course.geometry, assets.course.props, redraw.value);
  if (!requested.ok()) return core::failed(requested.error);
  const std::vector<geometry::TextureRequest>& requests = requested.value;
  assets.course.redrawTexture = redraw.value;
  const std::span<const std::uint8_t> chain = courseView.bytes().subspan(assets.course.geometry.textureChainOffset, assets.course.geometry.textureChainBytes);
  const std::span<const std::uint8_t> chains[] = {chain};
  auto memory = composeCourseMemory(chains);
  if (!memory.ok()) return core::failed("the course's textures: " + memory.error);
  auto textures = readCourseTextures(memory.value, requests, threads);
  if (!textures.ok()) return core::failed("the course's textures: " + textures.error);
  // The props file's 24 chains: what each changes over the course's memory, kept sparse for the picture to choose among (the animated textures, docs/formats/COURSE_MODEL.md 9).
  const geometry::FileView propsView = geometry::FileView::stored(propsFile.value);
  const std::vector<std::span<const std::uint8_t>> propChains = geometry::frameChainBytes(propsView, assets.course.props);
  auto variants = makeCourseTextureVariants(memory.value, propChains, requests, threads);
  if (!variants.ok()) return core::failed("the animated textures: " + variants.error);
  assets.courseVariants = std::move(variants.value);
  assets.courseTextures = std::move(textures.value);   // indexed: the renderer expands each in the rectangle its draws sample (docs/status/k8/memory.md P1)
  return core::done();
}

// RR2 project: the window reflection of a glass range as RR5's courses hold theirs (measured over the redraws of the disc's courses: 99.9 % of their triangles): the reflection's u is the turn of the
// corner round the building's point plus the turn the wall faces, less a quarter; its v is 1 at the point's height and falls by one over 1280 units upwards (80 m; y runs down).
geometry::RedrawBatch glassRedraw(const ModCourseBlock& block, const ModCourseRange& range) {
  constexpr float kTurn = 6.28318530718f, kPictureHeight = 1280.0f, kPointAboveFoot = 234.0f;   // (the last: the median of the disc's points)
  geometry::RedrawBatch redraw;
  const auto corner = [&](std::uint32_t k) -> const geometry::CourseVertex& { return block.vertices[block.indices[range.first + k]]; };
  std::array<float, 3> point = range.glassPoint;
  if (!range.hasGlassPoint) {
    std::array<float, 3> low, high;
    for (std::size_t c = 0; c < 3; ++c) low[c] = high[c] = corner(0).position[c];
    for (std::uint32_t k = 1; k < range.count; ++k) {
      for (std::size_t c = 0; c < 3; ++c) {
        low[c] = std::min(low[c], corner(k).position[c]);
        high[c] = std::max(high[c], corner(k).position[c]);
      }
    }
    point = {(low[0] + high[0]) / 2, high[1] - kPointAboveFoot, (low[2] + high[2]) / 2};
  }
  std::copy(point.begin(), point.end(), redraw.position);
  redraw.uv.resize(range.count);
  for (std::uint32_t k = 0; k + 2 < range.count; k += 3) {
    const float *a = corner(k).position, *b = corner(k + 1).position, *c = corner(k + 2).position;
    // the way the wall faces: the RR2 triangles' own winding (the cross product points into the building)
    const float faceX = -((b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]));
    const float faceZ = -((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]));
    const float faces = std::atan2(faceX, faceZ) / kTurn;
    float first = 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
      const float* at = corner(k + i).position;
      float turn = std::atan2(at[0] - point[0], at[2] - point[2]) / kTurn;
      if (i == 0) first = turn;
      else turn -= std::round(turn - first);   // the short way round, so that no triangle crosses the whole picture
      redraw.uv[k + i] = {turn + faces - 0.25f, 1.0f + (at[1] - point[1]) / kPictureHeight};
    }
  }
  return redraw;
}

// RR2 project: the lamps of lamps.txt as the RR5's own points of light (pass 2, program 0x60), each in the block that has the nearest corner: the halo is drawn with the block, and RT lighting adds
// the lamp's light to the painted one.
void addModLamps(const ModCourse& mod, geometry::CourseGeometry& made) {
  constexpr std::uint8_t kLampAlpha = 0x80, kHaloAlpha = 30;   // (as every lamp of the RR5's)
  for (const ModLamp& lamp : mod.lamps) {
    std::size_t nearest = 0;
    float least = std::numeric_limits<float>::max();
    for (std::size_t b = 0; lamp.halo && b < mod.blocks.size(); ++b) {   // (only a halo is drawn with its block: a panel's light is the whole course's)
      for (const geometry::CourseVertex& v : mod.blocks[b].vertices) {
        const float x = v.position[0] - lamp.position[0], y = v.position[1] - lamp.position[1], z = v.position[2] - lamp.position[2];
        const float distance = x * x + y * y + z * z;
        if (distance < least) {
          least = distance;
          nearest = b;
        }
      }
    }
    if (nearest >= made.blocks.size()) return;
    geometry::PassGeometry& glow = made.blocks[nearest].passes[2];
    glow.order.push_back({geometry::BatchKind::Glow, 0x60, static_cast<std::uint32_t>(glow.glows.size())});
    glow.glows.push_back({{lamp.colour[0], lamp.colour[1], lamp.colour[2], lamp.halo ? kLampAlpha : std::uint8_t{0}}, lamp.halo ? kHaloAlpha : std::uint8_t{0}, {lamp.position}, lamp.range});
  }
}

// RR2 project: a mod course's scenery in place of the disc course's blocks and props (assets/mod_course.h). The sky stays the course's unless the mod has one. The materials are the course's own:
// the first opaque, cut-out and blended textured strip materials of its blocks (an opaque one stands in for a missing other), each with the mod picture's key; a block's
// opaque and cut-out ranges go to pass 0, its blended ones to pass 1 (drawn after: the course's own passes' order). The pictures join the course's textures under keys
// above every address the course's memory has (`kModCourseTextureBase`).
core::Status applyModCourseScene(const ModCourse& mod, RenderAssets& assets) {
  std::optional<geometry::Material> opaque, cut, blended;
  for (const geometry::CourseBlock& block : assets.course.geometry.blocks) {
    for (unsigned p = 0; p < 2; ++p) {
      for (const geometry::DrawRange& range : block.passes[p].mesh.ranges) {
        const geometry::Material& m = range.material;
        if (!m.primitive.textured) continue;
        if (m.primitive.blended && !m.alphaTest.enabled) { if (!blended) blended = m; }
        else if (m.alphaTest.enabled) { if (!cut) cut = m; }
        else if (!opaque) opaque = m;
      }
    }
  }
  if (!opaque) opaque = cut ? cut : blended;
  if (!opaque) return core::failed("the mod course " + mod.folder + ": the base course has no textured material to take");
  if (!cut) cut = opaque;
  if (!blended) blended = opaque;
  auto log2 = [](std::uint32_t n) { std::uint8_t l = 0; while ((1u << l) < n) ++l; return l; };
  const auto keyOf = [&](const geometry::Material& like, std::int32_t picture) {
    geometry::TextureKey key = like.texture;
    key.base = static_cast<std::uint16_t>(kModCourseTextureBase + picture);
    key.widthLog2 = log2(mod.pictures[static_cast<std::size_t>(picture)].width);
    key.heightLog2 = log2(mod.pictures[static_cast<std::size_t>(picture)].height);
    key.paletteBase = static_cast<std::uint16_t>(kModCourseTextureBase + picture);
    key.paletteOffset = 0;
    return key;
  };
  geometry::CourseGeometry made;
  made.sky = std::move(assets.course.geometry.sky);
  if (mod.light) made.paintedLight = mod.light->painted, made.overcast = mod.light->overcast;
  // RR2 project: the course's own sky (sky.kcs), as the game's records: its first block the dome (the record drawn first, 1), the others blended over it (record 0)
  if (!mod.sky.empty()) {
    constexpr std::int32_t kSkyTexture = 0xC00;   // (after the scene's pictures and the props': `applyModMovers`)
    made.sky.assign(2, {});
    for (std::size_t b = 0; b < mod.sky.size(); ++b) {
      geometry::PassGeometry& record = made.sky[b == 0 ? 1 : 0];
      const auto firstVertex = static_cast<std::uint32_t>(record.mesh.vertices.size()), firstIndex = static_cast<std::uint32_t>(record.mesh.indices.size());
      record.mesh.vertices.insert(record.mesh.vertices.end(), mod.sky[b].vertices.begin(), mod.sky[b].vertices.end());
      for (const std::uint32_t i : mod.sky[b].indices) record.mesh.indices.push_back(firstVertex + i);
      for (const ModCourseRange& range : mod.sky[b].ranges) {
        if (range.picture < 0) continue;
        const CpuTexture& picture = mod.skyPictures[static_cast<std::size_t>(range.picture)];
        geometry::Material material = *opaque;
        material.primitive.fogged = false;
        material.primitive.blended = b != 0;
        material.alphaTest.enabled = false;
        material.textureHasAlpha = b != 0;
        material.texture.base = material.texture.paletteBase = static_cast<std::uint16_t>(kModCourseTextureBase + kSkyTexture + range.picture);
        material.texture.widthLog2 = log2(picture.width);
        material.texture.heightLog2 = log2(picture.height);
        material.texture.paletteOffset = 0;
        material.wrap = geometry::Wrap{(range.flags & 4u) ? geometry::WrapMode::Clamp : geometry::WrapMode::Repeat, (range.flags & 8u) ? geometry::WrapMode::Clamp : geometry::WrapMode::Repeat};
        if (!assets.courseTextures.find(material.texture)) assets.courseTextures.add(material.texture, CourseTexture{{picture}});
        record.order.push_back({geometry::BatchKind::Strips, 0, static_cast<std::uint32_t>(record.mesh.ranges.size())});
        record.mesh.ranges.push_back({firstIndex + range.first, range.count, material});
      }
    }
  }
  const bool sheenLoaded = assets.courseTextures.find(assets.course.redrawTexture) != nullptr;
  std::size_t glassBatches = 0;
  for (const ModCourseBlock& block : mod.blocks) {
    geometry::CourseBlock cb;
    for (unsigned p = 0; p < 2; ++p) {
      geometry::PassGeometry& pass = cb.passes[p];
      pass.mesh.vertices = block.vertices;
      pass.mesh.indices = block.indices;
      for (const ModCourseRange& range : block.ranges) {
        if ((range.flags & 1u) != (p == 1 ? 1u : 0u)) continue;
        geometry::Material material = (range.flags & 1u) ? *blended : (range.flags & 2u) ? *cut : *opaque;
        if (range.picture < 0) material.primitive.textured = false;
        else material.texture = keyOf(material, range.picture);
        // the block's own wrap (KCS flags 4: u held at the picture's edge, 8: v held; else repeat), from the RR2 model's TWRAP: the base course's template wrap
        // left repeating pictures clamped, stretched into streaks [his screenshot]
        // the picture's alpha counts on blended and cut-out ranges (the RR2 blends and tests with the texel alpha [inferred]); the base course's
        // template can carry it off, and then a skyline board's clear sky drew solid [his screenshot: a dark slab floating through a building]
        material.textureHasAlpha = (range.flags & 3u) != 0;
        if ((range.flags & 64u) != 0) material.blend = geometry::Blend{geometry::ColourSource::Source, geometry::ColourSource::Zero, geometry::AlphaSource::Source, geometry::ColourSource::Destination, 0};   // additive (KCS 64: RR2's BLEND 0xA2)
        material.wrap = geometry::Wrap{(range.flags & 4u) ? geometry::WrapMode::Clamp : geometry::WrapMode::Repeat,
                                       (range.flags & 8u) ? geometry::WrapMode::Clamp : geometry::WrapMode::Repeat};
        material.untile = untileOf(mod, range);
        // the glass leaves its alpha in the picture (0 on a pane), which is what lets the reflection through (`convertRedrawnCourseMaterial`). A wall's is drawn as it is, neither blended nor tested by it;
        // see-through glass (KCS flag 1 as well) is blended as ever, and its panes' own alpha, under a half, is what it leaves.
        const bool isGlass = (range.flags & 16u) != 0 && (range.flags & 64u) == 0 && range.count > 0 && range.picture >= 0;
        if (isGlass) {
          material.textureHasAlpha = true;
          if (p == 0) {
            material.primitive.blended = false;
            material.alphaTest.enabled = false;
          }
        }
        pass.order.push_back({geometry::BatchKind::Strips, 0, static_cast<std::uint32_t>(pass.mesh.ranges.size())});
        pass.mesh.ranges.push_back({range.first, range.count, material, range.slide});
        // RR2 project: glass (KCS flag 16; tools/rr2_tracks/glass.py) gets the RR5 windows' own reflection: a redraw of the range with the course's reflection picture (program 0xA0)
        if (isGlass && sheenLoaded) {   // (only when the base course's reflection picture is loaded)
          ++glassBatches;
          geometry::RedrawBatch redraw = glassRedraw(block, range);
          redraw.redraws = static_cast<std::int32_t>(pass.order.size() - 1);
          pass.order.push_back({geometry::BatchKind::Redraw, 0xA0, static_cast<std::uint32_t>(pass.redraws.size())});
          pass.redraws.push_back(std::move(redraw));
        }
        if (range.picture >= 0 && !assets.courseTextures.find(material.texture)) {
          assets.courseTextures.add(material.texture, CourseTexture{{mod.pictures[static_cast<std::size_t>(range.picture)]}});
        }
      }
    }
    // RR2 project: the lamps (KCS flag 32: RR2's additive light pictures, the tunnels' strips among them) are also pass 3's steady light strips (program 0x61, Kamata's own: never
    // drawn there, they are drawn with the block; the RT bake lights the course from them as from RR5's blinking strips)
    {
      geometry::PassGeometry& lamps = cb.passes[3];
      for (const ModCourseRange& range : block.ranges) {
        if ((range.flags & 32u) == 0 || range.count == 0 || range.picture < 0) continue;
        geometry::Material material = *blended;
        material.texture = keyOf(material, range.picture);
        material.textureHasAlpha = true;
        const auto first = static_cast<std::uint32_t>(lamps.mesh.indices.size());
        for (std::uint32_t i = range.first; i < range.first + range.count; ++i) {
          geometry::CourseVertex v = block.vertices[block.indices[i]];
          v.colour[3] = 0.0f;   // the blink phase 0 (the lift's alpha over 128)
          lamps.mesh.indices.push_back(static_cast<std::uint32_t>(lamps.mesh.vertices.size()));
          lamps.mesh.vertices.push_back(v);
        }
        lamps.order.push_back({geometry::BatchKind::Strips, 0x61, static_cast<std::uint32_t>(lamps.mesh.ranges.size())});
        lamps.mesh.ranges.push_back({first, range.count, material});
      }
    }
    made.blocks.push_back(std::move(cb));
  }
  addModLamps(mod, made);
  assets.course.geometry = std::move(made);
  assets.course.props = {};
  std::printf("mods: course %s: %zu glass batches with the windows' sheen%s\n", mod.folder.c_str(), glassBatches, sheenLoaded ? "" : " (the base course's sheen picture is not loaded: none)");
  return core::done();
}

// RR2 project: a mod course's moving objects (assets/mod_course.h: props.kcs, anim.txt) as scenery types 0 and up, one a distinct pair of parts, in place of the disc's (the mod's races
// have no scenery events: `applyModCourseView`). Their materials are the mod course's own opaque and blended ones (the first of each its blocks draw), their pictures the props' own.
core::Status applyModMovers(const ModCourse& mod, RenderAssets& assets) {
  assets.scenery = {};
  if (mod.movers.empty() || mod.propParts.empty()) return core::done();
  std::optional<geometry::Material> opaque, blended;
  for (const geometry::CourseBlock& block : assets.course.geometry.blocks) {
    for (const geometry::DrawRange& r : block.passes[0].mesh.ranges) if (!opaque && r.material.primitive.textured) opaque = r.material;
    for (const geometry::DrawRange& r : block.passes[1].mesh.ranges) if (!blended && r.material.primitive.textured) blended = r.material;
  }
  if (!opaque) return core::done();
  if (!blended) blended = opaque;
  constexpr std::uint16_t kPropTextureBase = kModCourseTextureBase + 0x800;
  const auto keyOf = [&](const geometry::Material& like, std::int32_t picture) {
    geometry::TextureKey key = like.texture;
    const auto log2 = [](std::uint32_t v) { std::uint8_t l = 0; while ((1u << l) < v) ++l; return l; };
    key.base = static_cast<std::uint16_t>(kPropTextureBase + picture);
    key.widthLog2 = log2(mod.propPictures[static_cast<std::size_t>(picture)].width);
    key.heightLog2 = log2(mod.propPictures[static_cast<std::size_t>(picture)].height);
    key.paletteBase = key.base;
    key.paletteOffset = 0;
    return key;
  };
  const auto partOf = [&](const ModCourseBlock& block, RenderTextures& textures) {
    geometry::CarPart part;
    for (std::size_t i = 0; i < block.indices.size(); ++i) {
      const geometry::CourseVertex& v = block.vertices[block.indices[i]];
      geometry::CarVertex c{};
      std::copy(v.position, v.position + 3, c.position);
      std::copy(v.colour, v.colour + 4, c.colour);
      std::copy(v.uv, v.uv + 2, c.uv);
      part.mesh.vertices.push_back(c);
      part.mesh.indices.push_back(static_cast<std::uint32_t>(i));
    }
    for (std::size_t t = 0; t + 2 < part.mesh.vertices.size(); t += 3) {   // flat normals (each triangle has its own corners)
      float* a = part.mesh.vertices[t].position; float* b = part.mesh.vertices[t + 1].position; float* c = part.mesh.vertices[t + 2].position;
      const float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
      float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
      const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
      if (len > 0) { nx /= len; ny /= len; nz /= len; }
      for (std::size_t k = 0; k < 3; ++k) { part.mesh.vertices[t + k].normal[0] = nx; part.mesh.vertices[t + k].normal[1] = ny; part.mesh.vertices[t + k].normal[2] = nz; }
    }
    for (const ModCourseRange& range : block.ranges) {
      geometry::Material material = (range.flags & 1u) ? *blended : *opaque;
      if (range.picture < 0 || static_cast<std::size_t>(range.picture) >= mod.propPictures.size()) material.primitive.textured = false;
      else {
        material.texture = keyOf(material, range.picture);
        material.textureHasAlpha = (range.flags & 1u) != 0;
        if ((range.flags & 64u) != 0) material.blend = geometry::Blend{geometry::ColourSource::Source, geometry::ColourSource::Zero, geometry::AlphaSource::Source, geometry::ColourSource::Destination, 0};   // additive, as in the scene
        material.wrap = geometry::Wrap{(range.flags & 4u) ? geometry::WrapMode::Clamp : geometry::WrapMode::Repeat, (range.flags & 8u) ? geometry::WrapMode::Clamp : geometry::WrapMode::Repeat};
        if (!textures.find(material.texture)) textures.add(material.texture, expandTexture(CourseTexture{{mod.propPictures[static_cast<std::size_t>(range.picture)]}}));
      }
      // block type 4: lit by its normals, no environment pass, no table colour; type 1, a light's own (KCS 32: a camera flash), is not lit
      part.mesh.ranges.push_back({{range.first, range.count, material, range.slide}, static_cast<std::uint8_t>((range.flags & 32u) ? 1 : 4), (range.flags & 1u) != 0});
    }
    return part;
  };
  const auto kinds = modMoverKinds(mod);
  for (std::size_t k = 0; k < kinds.size(); ++k) {
    RenderSceneryType type;
    type.type = static_cast<std::uint32_t>(k);
    type.firstPart = static_cast<std::uint32_t>(assets.scenery.parts.size());
    for (const std::int32_t p : {kinds[k].first, kinds[k].second}) {
      if (p < 0 || static_cast<std::size_t>(p) >= mod.propParts.size()) continue;
      assets.scenery.parts.push_back(partOf(mod.propParts[static_cast<std::size_t>(p)], type.textures));
      ++type.parts;
    }
    assets.scenery.types.push_back(std::move(type));
  }
  addMaterials(assets.materials, assets.scenery.parts);
  return core::done();
}

void addCourseMaterials(RenderAssets& assets) {
  for (const geometry::CourseBlock& block : assets.course.geometry.blocks) {
    for (const geometry::PassGeometry& pass : block.passes) addMaterials(assets.materials, pass);
  }
  for (const geometry::PassGeometry& pass : assets.course.geometry.sky) addMaterials(assets.materials, pass);
  addMaterials(assets.materials, assets.course.props.parts);
}

// The scenery objects the race's events name: the pack of the course group, its part set and the types' pictures (nothing is read for a race with no events).
core::Status liftRenderScenery(GameFiles& game, std::uint32_t courseGroup, std::span<const SceneryTypeRequest> types, unsigned threads, RenderAssets& assets) {
  if (types.empty()) return core::done();
  const auto packFile = game.archive().readUnpacked(game.release().scenery.firstPackEntry + courseGroup);
  if (!packFile.ok()) return core::failed("the scenery pack: " + packFile.error);
  const auto pack = SceneryPack::parse(packFile.value);
  if (!pack.ok()) return core::failed("the scenery pack: " + pack.error);
  auto scenery = liftScenery(pack.value, types, threads);
  if (!scenery.ok()) return core::failed(scenery.error);
  addMaterials(assets.materials, scenery.value.parts);
  assets.scenery = std::move(scenery.value);
  return core::done();
}

// The chains of a model's variant bundle for a body variant and its part-set bundle for a part set (`0x22C598`: entries `+1` plus the body variant and `+7` plus the part set).
core::Status readBundles(GameFiles& game, std::size_t bodyEntry, std::int32_t variant, std::int32_t partSet, const std::string& car, CarChainSet& set) {
  const auto variants = game.archive().readUnpacked(bodyEntry + kCarVariantBundleEntry + static_cast<std::size_t>(variant));
  if (!variants.ok()) return core::failed(car + ": the texture bundle: " + variants.error);
  const auto parts = game.archive().readUnpacked(bodyEntry + kCarPartSetBundleEntry + static_cast<std::size_t>(partSet));
  if (!parts.ok()) return core::failed(car + ": the part-set bundle: " + parts.error);
  for (std::size_t i = 0; i < kCarVariantChains; ++i) {
    auto chain = carBundleChain(variants.value, kCarVariantChains, i);
    if (!chain.ok()) return core::failed(car + ": " + chain.error);
    set.variant.push_back(std::move(chain.value));
  }
  for (std::size_t i = 0; i < kCarPartSetChains; ++i) {
    auto chain = carBundleChain(parts.value, kCarPartSetChains, i);
    if (!chain.ok()) return core::failed(car + ": " + chain.error);
    set.partSet.push_back(std::move(chain.value));
  }
  return core::done();
}

// The two pop-up lamps' lids of a car show the same texels, mirrored, so a paint that is not the same on both sides needs a picture for each: in the keys of the second lid's ranges the buffer's width,
// which takes six bits, has this one too. The texels are those of the key without it.
constexpr std::uint8_t kSecondLid = 0x80;
bool secondLid(const geometry::TextureKey& key) { return (key.bufferWidth & kSecondLid) != 0; }

// The textured keys the parts a level can draw name, by the state of the cache they draw with (`carDrawnParts`). Fails for a part the model's set lacks.
core::Outcome<std::map<unsigned, std::set<geometry::TextureKey>>> keysByState(const RenderAssets& assets, const geometry::CarModel& model, unsigned modelNumber, unsigned level) {
  using Result = core::Outcome<std::map<unsigned, std::set<geometry::TextureKey>>>;
  std::map<unsigned, std::set<geometry::TextureKey>> keysOfState;
  for (const CarDrawnPart& drawn : carDrawnParts(assets.carLod, modelNumber, level)) {
    const std::vector<geometry::CarPart>& parts = drawn.set == CarPartSet::Body ? model.body : model.wheels;
    if (drawn.part >= parts.size()) {
      return Result::failure("the levels of detail name part " + std::to_string(drawn.part) + " of the " + (drawn.set == CarPartSet::Body ? "body" : "wheel") + " set, which has " +
                             std::to_string(parts.size()));
    }
    for (const geometry::CarRange& range : parts[drawn.part].mesh.ranges) {
      if (range.draw.material.primitive.textured) keysOfState[drawn.chainsPlayed].insert(range.draw.material.texture);
    }
  }
  return Result::success(std::move(keysOfState));
}

// The textures a car's parts draw with at every level of detail: per level, the chains play once on one memory and each state its parts draw with is read where the
// list has got to (the states are in ascending order).
core::Status makeCarLevels(const CarChainSet& chains, const geometry::CarModel& model, std::int32_t modelNumber, const std::string& car, const RenderAssets& assets,
                           CarPictures& pictures, RenderCar& out) {
  const std::string where = car + ": level ";
  for (unsigned level = 0; level < geometry::kCarLodLevels; ++level) {
    const std::vector<CarChainRef> chainList = carLodChains(assets.carLod, level);
    gs::ImageMemory memory;
    unsigned played = 0;
    const auto keysOfState = keysByState(assets, model, static_cast<unsigned>(modelNumber), level);
    if (!keysOfState.ok()) return core::failed(where + std::to_string(level) + ": " + keysOfState.error);
    for (const auto& [state, keys] : keysOfState.value) {
      if (state > chainList.size()) return core::failed(where + std::to_string(level) + " draws after " + std::to_string(state) + " chains of " + std::to_string(chainList.size()));
      if (const core::Status step = composeCarLodChains(chains, std::span<const CarChainRef>(chainList).subspan(played, state - played), memory); !step.ok()) {
        return core::failed(where + std::to_string(level) + ": " + step.error);
      }
      played = state;
      RenderCarState made;
      made.chainsPlayed = state;
      for (const geometry::TextureKey& key : keys) {
        geometry::TextureKey texels = key;
        texels.bufferWidth = static_cast<std::uint8_t>(texels.bufferWidth & ~kSecondLid);
        const auto texture = readCarTexture(memory, texels);
        if (!texture.ok()) return core::failed(where + std::to_string(level) + ", the texture at block " + std::to_string(key.base) + ": " + texture.error);
        made.textures.emplace(key, internCarTexture(pictures.textures, pictures.byHash, expandCarTexture(texture.value)));
      }
      out.levels[level].push_back(std::move(made));
    }
  }
  return core::done();
}

// A car whose files are read and painted and whose textures are not made yet.
struct PreparedCar {
  std::string name;  // "car 3 (model 8)", for the messages
  CarChainSet chains;
  RenderCar car;
  const ModCarPack* mod = nullptr;   // a mod car (RR2 project): its pictures come from the pack, not from chains
  std::array<std::uint8_t, 3> modPaint{};   // the mod car's paint: the car's first colour, added where its pictures' paint masks say (RR2's paint)
  std::optional<std::uint32_t> modNumber;   // the number its plates are repainted with (assets/car_number.h); none: RR2's stays
  std::optional<CarLivery> livery;          // the team career's paint (assets/car_livery.h)
  // For a game car with a livery: its printed designs, each painted all white and all black, its own first (what differs between the two is the paint).
  struct Design { CarChainSet white, black; };
  std::vector<Design> designs;
  std::shared_ptr<const ReadyCar> ready;    // RR2 project: `RaceCarRequest::ready`
  bool dropHidden = false;                  // RR2 project: `RaceCarRequest::dropHidden`
};

// ---- Mod cars (RR2 project) ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// A mod car's geometry in the part layout of its base model: every slot the base's sets have is filled (the pack's part, or one degenerate triangle with no texture), and the
// pack's ranges draw with the base's own materials (the shell's first textured range for the body, the wheel's for the wheels and the fixed pieces) and the pack's pictures as keys.
// The first textured range of block type `wantType` (6: a normal, the environment pass; 4: a normal), in part `preferred` first, then in any part; else any textured range.
geometry::Material templateMaterial(const std::vector<geometry::CarPart>& parts, std::size_t preferred, std::uint8_t wantType, std::uint8_t& blockType) {
  for (std::size_t pass = 0; pass < 3; ++pass) {
    for (std::size_t i = 0; i < parts.size(); ++i) {
      if (pass == 0 && i != preferred) continue;
      for (const geometry::CarRange& range : parts[i].mesh.ranges) {
        if (!range.draw.material.primitive.textured || (pass < 2 && range.blockType != wantType)) continue;
        blockType = range.blockType;
        return range.draw.material;
      }
    }
  }
  blockType = 4;
  return geometry::Material{};
}

geometry::CarPart degeneratePart(const geometry::Material& untextured) {
  geometry::CarPart part;
  part.mesh.vertices.resize(3);
  for (auto& v : part.mesh.vertices) for (float& c : v.colour) c = 1.0f;
  part.mesh.indices = {0, 1, 2};
  part.mesh.ranges.push_back({{0, 3, untextured}, 4});
  return part;
}

geometry::TextureKey modKey(const geometry::TextureKey& like, const ModCarPack& pack, std::int32_t picture) {
  geometry::TextureKey key = like;
  key.base = static_cast<std::uint16_t>(kModTextureBase + picture);
  auto log2 = [](std::uint32_t n) { std::uint8_t l = 0; while ((1u << l) < n) ++l; return l; };
  key.widthLog2 = log2(pack.pictures[static_cast<std::size_t>(picture)].width);
  key.heightLog2 = log2(pack.pictures[static_cast<std::size_t>(picture)].height);
  return key;
}

// The base model's shadow under a mod car: the base's as it is, but stretched to the pack's body where that is of another size altogether (RR2's micro cars and PAC-MAN's).
std::vector<geometry::ShadowPiece> shadowUnder(const ModCarPack& pack, const geometry::CarModel& base) {
  std::vector<geometry::ShadowPiece> shadow = base.shadow;
  if (base.body.empty() || base.body[0].mesh.vertices.empty()) return shadow;
  float least[2] = {1e9f, 1e9f}, most[2] = {-1e9f, -1e9f};   // the base's body, across and along
  for (const auto& vertex : base.body[0].mesh.vertices) {
    for (int k = 0; k < 2; ++k) {
      least[k] = std::min(least[k], vertex.position[static_cast<std::size_t>(2 * k)]);
      most[k] = std::max(most[k], vertex.position[static_cast<std::size_t>(2 * k)]);
    }
  }
  const float from[2] = {pack.sideFirst * 16.0f, pack.reachRear * 16.0f}, to[2] = {pack.sideSecond * 16.0f, pack.reachFront * 16.0f};   // metres to mesh units
  const float share[2] = {(to[0] - from[0]) / (most[0] - least[0]), (to[1] - from[1]) / (most[1] - least[1])};
  constexpr float kOwnSize = 0.8f;   // a body shorter or narrower than this share of the base's has its own shadow
  if (!(share[0] > 0.0f) || !(share[1] > 0.0f) || (share[0] >= kOwnSize && share[1] >= kOwnSize)) return shadow;
  for (geometry::ShadowPiece& piece : shadow) {
    for (auto& point : piece.points) {
      for (std::size_t k = 0; k < 2; ++k) point[2 * k] = from[k] + (point[2 * k] - least[k]) * share[k];
    }
  }
  return shadow;
}

geometry::CarModel modCarGeometry(const ModCarPack& pack, const geometry::CarModel& base) {
  std::uint8_t bodyType = 4, wheelType = 4, fixedType = 4;
  const geometry::Material bodyMaterial = templateMaterial(base.body, 0, 6, bodyType);     // the shell's: environment-mapped paint
  const geometry::Material wheelMaterial = templateMaterial(base.wheels, 0, 6, wheelType);  // the wheel's: blended by the texture's alpha (the tyre's cut-out)
  const geometry::Material fixedMaterial = templateMaterial(base.body, 6, 4, fixedType);   // the fixed piece's (brake)
  std::uint8_t glassType = 8, headType = 10, tailType = 11;
  const geometry::Material glassMaterial = templateMaterial(base.body, 1, 8, glassType);   // the glass's: environment-mapped, blended by the picture's alpha
  geometry::Material headMaterial = templateMaterial(base.body, 0, 10, headType);          // the head lamps': the colour of the car's table
  // RR2 project: as the tail lamps, the head lamps' glow writes no depth, so the lens's and housing's reflection is not cut where it is (RR5's block 10 is block 11's, [measured] model 0).
  headMaterial.alphaTest = {true, geometry::Compare::Never, geometry::kNoDepthWriteReference, geometry::AlphaFail::ColourOnly};
  geometry::Material tailMaterial = templateMaterial(base.body, 0, 11, tailType);          // the tail and brake lamps' (RR5's block 11: added by the picture's alpha, [measured] model 0)
  // RR2 project: the glow writes no depth (render/frontend/material.cpp), so the reflection of the housing and lens behind it is not cut where its alpha is high: the game's lamp test, marked.
  tailMaterial.alphaTest = {true, geometry::Compare::Never, geometry::kNoDepthWriteReference, geometry::AlphaFail::ColourOnly};
  // The glass is drawn over the cabin by its picture's alpha (RR2's glass texels: alpha 178), as the paint's blend states (source over), with no alpha test; the base's glass block (type 8) is opaque.
  geometry::Material glassOver = glassMaterial;
  glassOver.blend = bodyMaterial.blend;
  glassOver.primitive.blended = true;
  glassOver.textureHasAlpha = true;
  glassOver.alphaTest.enabled = false;
  // The cabin and black details (kind 6) and the tyre's rubber (kind 7) are drawn as RR5 draws its trim and tyres: block type 4, lit, no reflection.
  std::uint8_t trimType = 4, rubberType = 4;
  geometry::Material trimMaterial = templateMaterial(base.body, 0, 4, trimType);
  trimMaterial.blend = bodyMaterial.blend;   // source over: the glass pass's call of the underbody draws the cabin's texels at alpha 0, leaving the picture as it is
  trimMaterial.primitive.blended = true;
  trimMaterial.alphaTest.enabled = false;
  // RR2 project: the trim reads its picture's alpha (RR2's cut-out pieces: the exhaust tips, the tow hooks, the fog lamps' rims), so the texels RR2 left transparent around a piece are not drawn
  // (the car pass's test fails them at alpha 0 and the blend adds nothing). Without it the alpha was one and the whole quad showed, with the colour the transparent texels keep (Paul's playtest).
  trimMaterial.textureHasAlpha = true;
  // RR2 project: a lamp's lens (kind 8) is the paint, reflection and all, that writes no depth: the lamps' glow behind it then shows through it whole, under its reflection, where the
  // car pass's test (alpha above 0x40) would have let parts of the lens hide it (the 'tears' in the head lamps, Paul's playtest). The marked test: render/frontend/material.cpp.
  geometry::Material lensMaterial = bodyMaterial;
  lensMaterial.alphaTest = {true, geometry::Compare::Never, geometry::kNoDepthWriteReference, geometry::AlphaFail::ColourOnly};
  const geometry::Material rubberMaterial = templateMaterial(base.wheels, 0, 4, rubberType);
  // RR2 project: the brake disc's glow, as the base's own (block type 15: the alpha of the car's table, the picture's over the disc). It writes no depth: it only tints the disc.
  std::uint8_t brakeGlowType = 15;
  geometry::Material brakeGlowMaterial = templateMaterial(base.wheels, 0, 15, brakeGlowType);
  brakeGlowMaterial.alphaTest = {true, geometry::Compare::Never, geometry::kNoDepthWriteReference, geometry::AlphaFail::ColourOnly};
  geometry::Material untextured = bodyMaterial;
  untextured.primitive.textured = false;
  geometry::CarModel model;
  model.shadow = shadowUnder(pack, base);
  model.trails = base.trails;
  model.body.assign(base.body.size(), degeneratePart(untextured));
  model.wheels.assign(base.wheels.size(), degeneratePart(untextured));
  for (const ModCarPart& part : pack.parts) {
    std::vector<geometry::CarPart>& set = part.wheelSet ? model.wheels : model.body;
    if (part.index >= set.size()) continue;
    geometry::CarPart made;
    made.mesh.vertices = part.vertices;
    made.mesh.indices = part.indices;
    for (const ModCarPart::Range& range : part.ranges) {
      static constexpr std::size_t kKinds = kModBrakeGlowKind + 1;
      const geometry::Material* materials[kKinds] = {&bodyMaterial, &wheelMaterial, &fixedMaterial, &glassOver, &headMaterial, &tailMaterial, &trimMaterial, &rubberMaterial, &lensMaterial, &brakeGlowMaterial};
      const std::uint8_t types[kKinds] = {bodyType, wheelType, fixedType, glassType, headType, tailType, trimType, rubberType, bodyType, brakeGlowType};
      const std::size_t kind = range.kind < kKinds ? range.kind : 0;
      if (kind == kModBrakeGlowKind && brakeGlowType != 15) continue;   // a base with no glow of its own has no state to draw one with
      geometry::Material material = *materials[kind];
      if (range.texture < 0) material.primitive.textured = false;
      else material.texture = modKey(material.texture, pack, range.texture);
      if (kind == 3 && material.primitive.textured) material.texture.paletteBase = kModGlassKey;   // the glass's own key: only its texels are hidden in the underbody's first call (makeModCarLevels)
      made.mesh.ranges.push_back({{range.first, range.count, material}, types[kind]});
    }
    set[part.index] = std::move(made);
  }
  model.trails = modTrails(base.trails, model.body);
  return model;
}

// Where a part of the body lies on it at rest. A hinged piece's vertices are about its hinge (render/frontend/detail/car_frames.h, `extraPieceWorld`): a pop-up lamp, shut, has its fixed turn about y, a
// steering wheel held straight its own about x.
struct LiveryRest {
  std::array<float, 3> point{};
  core::Mat4 turn = core::identity();
  bool hinged = false, lids = false;   // lids: the pop-up lamps', one of them or both in one piece
  std::array<float, 3> normal(const float* n) const {
    const core::Vec4 v = core::transform(turn, {n[0], n[1], n[2], 0.0f});
    return {v.x, v.y, v.z};
  }
  std::array<float, 3> position(const float* p) const {
    const std::array<float, 3> v = normal(p);
    return {v[0] + point[0], v[1] + point[1], v[2] + point[2]};
  }
};

LiveryRest restOf(const CarDrawnPart& drawn, std::int32_t model, const ModCarPack* pack, const RenderAssets& assets) {
  LiveryRest rest;
  if (drawn.role != CarPartRole::ExtraPiece) return rest;
  for (const CarExtraHinge& hinge : assets.carExtraHinges) {
    if (pack != nullptr || hinge.model != model || hinge.piece != drawn.frameIndex) continue;
    rest = {hinge.hinge, core::identity(), true, hinge.turn == CarExtraTurn::Lamp};
    if (hinge.hasFixedTurn) rest.turn = hinge.turn == CarExtraTurn::Lamp ? core::rotationY(hinge.fixedTurn) : core::rotationX(hinge.fixedTurn);
  }
  if (pack != nullptr)
    for (const ModCarPack::Hinge& hinge : pack->hinges)
      if (hinge.piece == drawn.frameIndex) rest = {{hinge.point[0], hinge.point[1], hinge.point[2]}, core::rotationY(hinge.fixedTurn), true, true};
  return rest;
}

// The lid a triangle is of: 0 on the car's -x side, 1 on the other.
std::size_t lidOf(const std::vector<geometry::CarVertex>& vertices, std::span<const std::uint32_t> triangle, const LiveryRest& rest) {
  float x = 0;
  for (std::size_t k = 0; k < 3; ++k) x += rest.position(vertices[triangle[k]].position)[0];
  return x > 0 ? 1 : 0;
}

// Draws the second lid's triangles from ranges of their own, with keys of their own (`kSecondLid`).
void partLids(geometry::CarModel& model, std::int32_t number, const ModCarPack* pack, const RenderAssets& assets) {
  std::map<unsigned, LiveryRest> pieces;   // by their part, which several levels and states may draw
  for (unsigned level = 0; level < geometry::kCarLodLevels; ++level)
    for (const CarDrawnPart& drawn : carDrawnParts(assets.carLod, static_cast<unsigned>(number), level))
      if (const LiveryRest rest = restOf(drawn, number, pack, assets); rest.lids && drawn.set == CarPartSet::Body && drawn.part < model.body.size()) pieces.insert_or_assign(drawn.part, rest);
  for (const auto& [part, rest] : pieces) {
    geometry::CarMesh& mesh = model.body[part].mesh;
    std::vector<geometry::CarRange> ranges;
    for (const geometry::CarRange& range : mesh.ranges) {
      std::array<std::vector<std::uint32_t>, 2> lids;
      const auto indices = std::span<const std::uint32_t>(mesh.indices).subspan(range.draw.firstIndex, range.draw.indexCount);
      for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const auto triangle = indices.subspan(i, 3);
        std::vector<std::uint32_t>& lid = lids[lidOf(mesh.vertices, triangle, rest)];
        lid.insert(lid.end(), triangle.begin(), triangle.end());
      }
      std::uint32_t first = range.draw.firstIndex;
      for (std::size_t lid = 0; lid < lids.size(); ++lid) {
        if (lids[lid].empty()) continue;
        std::copy(lids[lid].begin(), lids[lid].end(), mesh.indices.begin() + first);
        geometry::CarRange own = range;
        own.draw.firstIndex = first;
        own.draw.indexCount = static_cast<std::uint32_t>(lids[lid].size());
        if (lid == 1) own.draw.material.texture.bufferWidth |= kSecondLid;
        ranges.push_back(own);
        first += own.draw.indexCount;
      }
    }
    mesh.ranges = std::move(ranges);
  }
}

// The painted shell with the first lid, and with the second in its place.
struct LiverySides {
  std::array<std::vector<LiveryTriangle>, 2> with;
  bool second = false;   // the body has a second lid
};

// The triangles of a car's painted shell, for the livery.
void addLiveryTriangles(const std::vector<geometry::CarVertex>& vertices, std::span<const std::uint32_t> indices, const LiveryRest& rest, std::uint32_t sheet, bool nearest, LiverySides& out) {
  for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
    LiveryTriangle t;
    t.sheet = sheet;
    t.nearest = nearest;
    for (std::size_t k = 0; k < 3; ++k) {
      const geometry::CarVertex& v = vertices[indices[i + k]];
      t.position[k] = rest.position(v.position);
      t.normal[k] = rest.normal(v.normal);
      t.uv[k] = {v.uv[0], v.uv[1]};
    }
    const std::size_t lid = rest.lids ? lidOf(vertices, indices.subspan(i, 3), rest) : 0;
    for (std::size_t side = 0; side < out.with.size(); ++side) if (!rest.lids || lid == side) out.with[side].push_back(t);
    out.second = out.second || lid == 1;
  }
}

// The triangles of the rest of its body.
void addLiveryFacets(const std::vector<geometry::CarVertex>& vertices, std::span<const std::uint32_t> indices, const LiveryRest& rest, std::vector<LiveryFacet>& out) {
  for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
    LiveryFacet t;
    for (std::size_t k = 0; k < 3; ++k) t[k] = rest.position(vertices[indices[i + k]].position);
    out.push_back(t);
  }
}

// The pictures of a body in its livery: with the first lid's paint, and with the second's.
struct LiveryPictures { std::vector<std::vector<std::uint32_t>> first, second; };
LiveryPictures paintSides(std::span<const LiverySheet> sheets, const LiverySides& triangles, std::span<const LiveryFacet> others, const CarLivery& livery, std::optional<std::vector<StickerPlace>>& places) {
  LiveryPictures out;
  out.first = paintLivery(sheets, triangles.with[0], others, livery, &places);
  if (triangles.second) out.second = paintLivery(sheets, triangles.with[1], others, livery, &places);
  return out;
}

// The pictures of a mod car that take paint, in the livery's. A body comes in packs that differ by their prints (`fiera_0_s`, `_r`, `_z`), laid out alike: together they show the body without them.
std::map<std::pair<std::size_t, bool>, std::vector<std::uint32_t>> modLiveryPictures(const ModCarPack& pack, const std::map<std::size_t, std::vector<std::uint32_t>>& numbered, const CarLivery& livery, std::int32_t model, const RenderAssets& assets) {
  const bool design = liveryDesign(livery.scheme) >= 0;   // one of the car's own, prints and all
  std::vector<const ModCarPack*> designs = {&pack};
  const std::string body = pack.name.substr(0, pack.name.find_last_of('_') + 1);
  if (!design) for (const ModCarPack& other : modCars()) if (&other != &pack && !body.empty() && other.name.size() == body.size() + 1 && other.name.compare(0, body.size(), body) == 0) designs.push_back(&other);
  // The hinged pieces (the pop-up lamps' lids) by their part: they take the paint where they lie shut, but no sticker, which would come apart when they open.
  std::map<std::uint32_t, LiveryRest> hinged;
  std::set<std::uint32_t> nearest = {0, 1};   // the body and the underbody of the nearest level of detail
  for (unsigned level = 0; level < geometry::kCarLodLevels; ++level)
    for (const CarDrawnPart& drawn : carDrawnParts(assets.carLod, static_cast<unsigned>(model), level)) {
      if (drawn.set != CarPartSet::Body || drawn.role != CarPartRole::ExtraPiece) continue;
      hinged.insert_or_assign(drawn.part, restOf(drawn, model, &pack, assets));
      if (level == 0) nearest.insert(drawn.part);
    }
  const auto rest = [&](std::uint32_t part) {
    const auto it = hinged.find(part);
    return it != hinged.end() ? it->second : LiveryRest{};
  };
  std::vector<LiverySheet> sheets;
  std::vector<std::size_t> pictures;
  LiverySides triangles;
  // The designs' painted pictures come in one order, but not always at the same number (the ABEILLE's EXTRA).
  const auto painted = [](const ModCarPicture& picture) { return !picture.rgba.empty() && picture.paintMask.size() == picture.rgba.size(); };
  const auto paintedAt = [&](const ModCarPack& design, std::size_t place) -> const ModCarPicture* {
    for (const ModCarPicture& picture : design.pictures) if (painted(picture) && place-- == 0) return &picture;
    return nullptr;
  };
  std::size_t place = 0;   // among the painted ones
  for (std::size_t p = 0; p < pack.pictures.size(); ++p) {
    const ModCarPicture& own = pack.pictures[p];
    if (!painted(own)) continue;
    std::vector<LiverySheet> prints;
    for (const ModCarPack* design : designs) {
      const ModCarPicture* const same = paintedAt(*design, place);
      if (same == nullptr || same->width != own.width || same->height != own.height) continue;
      prints.push_back({own.width, own.height, same->rgba, same->paintMask, {}});
    }
    ++place;
    if (const auto it = numbered.find(p); it != numbered.end()) prints[0].base = it->second;
    std::vector<std::uint8_t>& kept = prints[0].kept;
    kept.assign(own.rgba.size(), 0);
    for (const CarNumberPlate& plate : pack.numberPlates) {
      if (std::find(plate.pictures.begin(), plate.pictures.end(), p) == plate.pictures.end()) continue;
      const float w = static_cast<float>(own.width), h = static_cast<float>(own.height);
      const float rx = plate.right[0] * w, ry = plate.right[1] * h, dx = plate.down[0] * w, dy = plate.down[1] * h, area = rx * dy - ry * dx;
      if (area == 0) continue;
      for (std::uint32_t y = 0; y < own.height; ++y)
        for (std::uint32_t x = 0; x < own.width; ++x) {
          const float ax = static_cast<float>(x) + 0.5f - plate.centre[0] * w, ay = static_cast<float>(y) + 0.5f - plate.centre[1] * h;
          if (std::abs((ax * dy - ay * dx) / area) <= 1.0f && std::abs((ay * rx - ax * ry) / area) <= 1.0f) kept[std::size_t{y} * own.width + x] = 1;
        }
    }
    const std::uint32_t sheet = static_cast<std::uint32_t>(sheets.size());
    for (const ModCarPart& part : pack.parts) {
      if (part.wheelSet) continue;
      for (const ModCarPart::Range& r : part.ranges)
        if (r.texture == static_cast<std::int32_t>(p) && (r.kind == 0 || r.kind == 8)) addLiveryTriangles(part.vertices, std::span<const std::uint32_t>(part.indices).subspan(r.first, r.count), rest(part.index), sheet, nearest.contains(part.index) && !hinged.contains(part.index), triangles);
    }
    sheets.push_back(withoutPrints(prints));
    pictures.push_back(p);
  }
  std::vector<LiveryFacet> others;
  for (const ModCarPart& part : pack.parts) {
    if (part.wheelSet || !nearest.contains(part.index)) continue;
    for (const ModCarPart::Range& r : part.ranges) {
      const bool shell = (r.kind == 0 || r.kind == 8) && r.texture >= 0 && std::find(pictures.begin(), pictures.end(), static_cast<std::size_t>(r.texture)) != pictures.end();
      const bool glow = r.kind == 4 || r.kind == 5;   // drawn into the lamps, behind their lenses
      if ((!shell && !glow) || hinged.contains(part.index)) addLiveryFacets(part.vertices, std::span<const std::uint32_t>(part.indices).subspan(r.first, r.count), rest(part.index), others);
    }
  }
  std::optional<std::vector<StickerPlace>> places;
  LiveryPictures made = paintSides(sheets, triangles, others, livery, places);
  std::map<std::pair<std::size_t, bool>, std::vector<std::uint32_t>> out;   // by the picture, and whether it is the second lid's
  for (std::size_t s = 0; s < made.first.size(); ++s) out.emplace(std::pair{pictures[s], false}, std::move(made.first[s]));
  for (std::size_t s = 0; s < made.second.size(); ++s) out.emplace(std::pair{pictures[s], true}, std::move(made.second[s]));
  return out;
}

// A mod car's levels: every state its parts draw with holds every key its parts name, read from the pack's pictures.
// `number`: the car's (the player's team's or the rival's own), written on the plates in copies of the pack's pictures.
core::Status makeModCarLevels(const ModCarPack& pack, const std::array<std::uint8_t, 3>& paint, std::optional<std::uint32_t> number, const CarLivery* livery, const geometry::CarModel& model, std::int32_t modelNumber, const RenderAssets& assets, bool dropHidden, CarPictures& pictures, RenderCar& out) {
  // The window glass as the game's (car-draw-passes 9): in the underbody's slots with the cabin, which the draw calls twice: first before the bodies (the glass's texels are then at alpha 0: nothing of
  // them is drawn) and last in the glass pass (the cabin's texels at alpha 0 there, the glass's its own): so the glass is drawn as the game's glass, over every body.
  // RR2 project: the glass is hidden by its own key (kModGlassKey, modCarGeometry), not by its picture: a picture the glass shares with the body's pieces (the lamps, the trim's cut-out pieces)
  // keeps its alpha for them in that call, and the glass's texels are never hidden as the cabin's.
  std::map<std::size_t, std::vector<std::uint32_t>> numbered;
  if (number) {
    const std::string digits = carNumberDigits(*number);
    for (const CarNumberPlate& plate : pack.numberPlates) {
      for (const std::size_t picture : plate.pictures) {
        if (picture >= pack.pictures.size()) continue;
        const ModCarPicture& own = pack.pictures[picture];
        const auto copy = numbered.try_emplace(picture, own.rgba).first;
        paintCarNumber(copy->second, own.width, own.height, plate, digits);
      }
    }
  }
  std::map<std::pair<std::size_t, bool>, std::vector<std::uint32_t>> painted;
  if (livery != nullptr) painted = modLiveryPictures(pack, numbered, *livery, modelNumber, assets);
  std::vector<bool> cabinPicture(pack.pictures.size(), false);
  for (const ModCarPart& part : pack.parts) {
    if (part.wheelSet || (part.index != 1 && part.index != 3)) continue;
    for (const ModCarPart::Range& r : part.ranges) {
      if (r.texture < 0 || static_cast<std::size_t>(r.texture) >= pack.pictures.size()) continue;
      if (r.kind == 6) cabinPicture[static_cast<std::size_t>(r.texture)] = true;
    }
  }
  for (unsigned level = 0; level < geometry::kCarLodLevels; ++level) {
    std::optional<unsigned> firstUnderbody, glassState;
    for (const CarDrawnPart& drawn : carDrawnParts(assets.carLod, static_cast<unsigned>(modelNumber), level)) {
      if (drawn.role != CarPartRole::Underbody) continue;
      if (drawn.glassProper) glassState = drawn.chainsPlayed;
      else if (!firstUnderbody) firstUnderbody = drawn.chainsPlayed;
    }
    const auto keysOfState = keysByState(assets, model, static_cast<unsigned>(modelNumber), level);
    if (!keysOfState.ok()) return core::failed("mod car " + pack.name + ", level " + std::to_string(level) + ": " + keysOfState.error);
    for (const auto& [state, keys] : keysOfState.value) {
      RenderCarState made;
      made.chainsPlayed = state;
      for (const geometry::TextureKey& key : keys) {
        const std::size_t picture = static_cast<std::size_t>(key.base - kModTextureBase);
        if (key.base < kModTextureBase || picture >= pack.pictures.size()) return core::failed("mod car " + pack.name + " names a picture it does not hold");
        RenderTexture texture;
        texture.width = pack.pictures[picture].width;
        texture.height = pack.pictures[picture].height;
        const auto withNumber = numbered.find(picture);
        const auto inLivery = painted.find({picture, secondLid(key)});
        texture.levels.push_back(inLivery != painted.end() ? inLivery->second : withNumber != numbered.end() ? withNumber->second : pack.pictures[picture].rgba);
        const bool glassKey = key.paletteBase == kModGlassKey;
        const bool hidden = (firstUnderbody && state == *firstUnderbody && glassKey) || (glassState && state == *glassState && !glassKey && cabinPicture[picture]);
        if (hidden && dropHidden) {   // nothing of it is ever seen: one clear texel does
          texture.width = texture.height = 1;
          texture.levels[0].assign(1, 0u);
          made.textures.emplace(key, internCarTexture(pictures.textures, pictures.byHash, std::move(texture)));
          continue;
        }
        if (hidden) for (std::uint32_t& px : texture.levels[0]) px &= 0x00FFFFFFu;
        if (const std::vector<std::uint8_t>& mask = pack.pictures[picture].paintMask; inLivery == painted.end() && mask.size() == texture.levels[0].size()) {
          for (std::size_t i = 0; i < mask.size(); ++i) {   // RR2's paint: the base palette plus the mask times the colour (rts.py's rgba)
            if (mask[i] == 0) continue;
            std::uint32_t& px = texture.levels[0][i];
            std::uint32_t out = px & 0xFF000000u;
            for (unsigned c = 0; c < 3; ++c) out |= std::min<std::uint32_t>(255, ((px >> (8 * c)) & 0xFF) + mask[i] * paint[c] / 255u) << (8 * c);
            px = out;
          }
        }
        made.textures.emplace(key, internCarTexture(pictures.textures, pictures.byHash, std::move(texture)));
      }
      out.levels[level].push_back(std::move(made));
    }
  }
  return core::done();
}

// The pack of an RR2 car's design (0 its S, 1 its R, 2 its Z), if it has the same pictures; else the pack itself.
const ModCarPack& modCarOfDesign(const ModCarPack& pack, std::int32_t design) {
  constexpr std::string_view kDesigns = "srz";
  static_assert(kDesigns.size() == static_cast<std::size_t>(kLiveryDesigns));
  if (design < 0 || pack.name.size() < 2 || pack.name[pack.name.size() - 2] != '_') return pack;
  const std::string name = pack.name.substr(0, pack.name.size() - 1) + kDesigns[static_cast<std::size_t>(design)];
  for (const ModCarPack& other : modCars()) {
    if (other.name != name || other.pictures.size() != pack.pictures.size() || other.parts.size() != pack.parts.size()) continue;
    const auto alike = [](const ModCarPicture& a, const ModCarPicture& b) { return a.width == b.width && a.height == b.height && a.paintMask.size() == b.paintMask.size(); };
    if (std::equal(pack.pictures.begin(), pack.pictures.end(), other.pictures.begin(), alike)) return other;
  }
  return pack;
}

// One car of the grid, up to its chains: its model's geometry (once per model), its texture file painted and the chains of its bundles. Reads the disc, so one car after the other.
core::Status prepareRenderCar(GameFiles& game, const ExecutableImage& image, const CoursePack* pack, std::size_t index, const RaceCarRequest& request, bool liveries, RenderAssets& assets,
                              std::map<std::int32_t, geometry::CarModel>& bases, PreparedCar& out) {
  const ReleaseInfo& release = game.release();
  const GeometryRelease& geometry = release.geometry;
  const std::string car = "car " + std::to_string(index) + " (model " + std::to_string(request.model) + ")";
  if (isModCarModel(request.model)) {
    const ModCarPack* mod = modCarOfModel(request.model);
    if (mod == nullptr) return core::failed(car + ": a mod car model with no mod car loaded");
    if (mod->baseModel < 0 || mod->baseModel >= geometry.carModels) return core::failed(car + ": the mod car's base model " + std::to_string(mod->baseModel) + " is not one of the disc's");
    if (assets.carModels.count(request.model) == 0) {
      auto known = bases.find(mod->baseModel);   // (most mod cars have one of a few bases: each is read and lifted once)
      if (known == bases.end()) {
        const auto body = game.archive().readUnpacked(geometry.firstCarEntry + std::size_t{geometry.entriesPerCar} * static_cast<std::size_t>(mod->baseModel));
        if (!body.ok()) return core::failed(car + ": the base model's body file: " + body.error);
        auto base = geometry::liftCarModel(geometry::FileView::stored(body.value));
        if (!base.ok()) return core::failed(car + ": the base model's geometry: " + base.error);
        known = bases.emplace(mod->baseModel, std::move(base.value)).first;
      }
      geometry::CarModel model = modCarGeometry(*mod, known->second);
      if (liveries) partLids(model, request.model, mod, assets);
      addMaterials(assets.materials, model.body);
      addMaterials(assets.materials, model.wheels);
      assets.carModels.emplace(request.model, std::move(model));
    }
    out.name = car + " (mod " + mod->name + ")";
    out.mod = request.livery ? &modCarOfDesign(*mod, liveryDesign(request.livery->scheme)) : mod;
    // The paint, as the game's cars take theirs: the caller's own colours, or the course pack's table row of the base model's.
    CarColours colours = request.ownColours;
    if (request.colour >= 0 && pack != nullptr) {
      if (const auto entry = carColourEntry(mod->baseModel, 0, request.colour); entry.ok()) colours = pack->colours[entry.value];
    }
    out.modPaint = colours[0];
    out.modNumber = request.number;
    out.dropHidden = request.dropHidden;
    out.livery = request.livery;
    out.car.model = request.model;
    out.car.bodyVariant = 0;
    out.car.partSet = 0;
    return core::done();
  }
  if (request.model < 0 || request.model >= geometry.carModels) return core::failed(car + ": the disc has " + std::to_string(geometry.carModels) + " models");
  if (request.bodyVariant < 0 || request.bodyVariant >= kCarBodyVariants) {
    return core::failed(car + ": the body variant " + std::to_string(request.bodyVariant) + " is not 0 to " + std::to_string(kCarBodyVariants - 1));
  }
  if (request.partSet < 0 || request.partSet >= kCarPartSets) return core::failed(car + ": the part set " + std::to_string(request.partSet) + " is not 0 to " + std::to_string(kCarPartSets - 1));
  const std::size_t bodyEntry = geometry.firstCarEntry + std::size_t{geometry.entriesPerCar} * static_cast<std::size_t>(request.model);
  // RR2 project: a livery may be one of the car's own designs, in its four colours, and may choose the wheels.
  const std::int32_t design = request.livery ? liveryDesign(request.livery->scheme) : -1;
  const std::int32_t bodyVariant = design >= 0 ? design : request.bodyVariant;
  const std::int32_t partSet = request.livery && request.livery->wheels >= 0 ? request.livery->wheels : request.partSet;
  if (assets.carModels.count(request.model) == 0) {
    const auto body = game.archive().readUnpacked(bodyEntry);
    if (!body.ok()) return core::failed(car + ": the body file: " + body.error);
    auto model = geometry::liftCarModel(geometry::FileView::stored(body.value));
    if (!model.ok()) return core::failed(car + ": the geometry: " + model.error);
    if (liveries) partLids(model.value, request.model, nullptr, assets);
    addMaterials(assets.materials, model.value.body);
    addMaterials(assets.materials, model.value.wheels);
    assets.carModels.emplace(request.model, std::move(model.value));
  }
  out.name = car;
  if (request.ready) return core::done();   // RR2 project: its pictures are made
  auto file = game.archive().readUnpacked(bodyEntry + kCarTextureFileEntry + static_cast<std::size_t>(bodyVariant));
  if (!file.ok()) return core::failed(car + ": the texture file: " + file.error);
  CarPaint paint;
  paint.number = request.number;
  if (request.colour < 0) {
    paint.colours = request.ownColours;
  } else {
    if (pack == nullptr) return core::failed(car + ": the colours are the course pack's table and the caller gave no pack");
    const auto entry = carColourEntry(request.model, bodyVariant, request.colour);
    if (!entry.ok()) return core::failed(car + ": the colours: " + entry.error);
    paint.colours = pack->colours[entry.value];
  }
  // What the livery does not reach (the windows' posts lie outside the shell's painted draws) takes its first colour.
  if (design >= 0) paint.colours = request.livery->colours;
  else if (request.livery) for (auto& colour : paint.colours) colour = request.livery->colours[0];
  if (const core::Status painted = paintCarTextureFile(file.value, paint, image, release.paint); !painted.ok()) return core::failed(car + ": the paint: " + painted.error);
  if (const core::Status bundles = readBundles(game, bodyEntry, bodyVariant, partSet, car, out.chains); !bundles.ok()) return bundles;
  for (std::size_t section = 0; section < out.chains.painted.size(); ++section) {
    auto stream = carSectionStream(file.value, section, image);
    if (!stream.ok()) return core::failed(car + ": the texture: " + stream.error);
    out.chains.painted[section] = std::move(stream.value);
  }
  if (request.livery) {
    out.livery = request.livery;
    for (std::int32_t k = 0; k < (design >= 0 ? 1 : kCarBodyVariants); ++k) {   // (the others tell the prints from the paint: a design keeps its own)
      const std::int32_t variant = (bodyVariant + k) % kCarBodyVariants;
      PreparedCar::Design design;
      for (const bool white : {true, false}) {
        CarChainSet& chains = white ? design.white : design.black;
        auto painted = game.archive().readUnpacked(bodyEntry + kCarTextureFileEntry + static_cast<std::size_t>(variant));
        if (!painted.ok()) return core::failed(car + ": the texture file: " + painted.error);
        CarPaint plain = paint;
        for (auto& colour : plain.colours) colour.fill(white ? 255 : 0);
        if (const core::Status s = paintCarTextureFile(painted.value, plain, image, release.paint); !s.ok()) return core::failed(car + ": the paint: " + s.error);
        if (const core::Status s = readBundles(game, bodyEntry, variant, partSet, car, chains); !s.ok()) return s;
        for (std::size_t section = 0; section < chains.painted.size(); ++section) {
          auto stream = carSectionStream(painted.value, section, image);
          if (!stream.ok()) return core::failed(car + ": the texture: " + stream.error);
          chains.painted[section] = std::move(stream.value);
        }
      }
      out.designs.push_back(std::move(design));
    }
  }
  out.car.model = request.model;
  out.car.bodyVariant = bodyVariant;
  out.car.partSet = partSet;
  return core::done();
}

// A game car's painted pictures in the livery's paint, level by level (each level of detail has pictures of its own).
core::Status paintGameCar(PreparedCar& car, const geometry::CarModel& model, const RenderAssets& assets, CarPictures& pictures) {
  constexpr std::uint8_t kPaintType = 6;
  struct Made { RenderCar white, black; CarPictures whites, blacks; };
  std::vector<Made> designs(car.designs.size());
  for (std::size_t d = 0; d < designs.size(); ++d) {
    if (const core::Status s = makeCarLevels(car.designs[d].white, model, car.car.model, car.name, assets, designs[d].whites, designs[d].white); !s.ok()) return s;
    if (const core::Status s = makeCarLevels(car.designs[d].black, model, car.car.model, car.name, assets, designs[d].blacks, designs[d].black); !s.ok()) return s;
  }
  std::optional<std::vector<StickerPlace>> places;   // the nearest level's, for all
  for (unsigned level = 0; level < geometry::kCarLodLevels; ++level) {
    // One sheet a picture: a picture that several keys or states name is painted once.
    std::map<std::uint32_t, std::uint32_t> sheetOf;   // by the car's own picture
    std::vector<LiverySheet> sheets;
    LiverySides triangles;
    std::vector<LiveryFacet> others;
    for (const CarDrawnPart& drawn : carDrawnParts(assets.carLod, static_cast<unsigned>(car.car.model), level)) {
      if (drawn.set != CarPartSet::Body) continue;
      const geometry::CarMesh& mesh = model.body[drawn.part].mesh;
      const LiveryRest rest = restOf(drawn, car.car.model, nullptr, assets);
      std::vector<RenderCarState>& states = car.car.levels[level];
      const auto state = std::find_if(states.begin(), states.end(), [&](const RenderCarState& s) { return s.chainsPlayed == drawn.chainsPlayed; });
      if (state == states.end()) continue;
      const std::size_t at = static_cast<std::size_t>(state - states.begin());
      for (const geometry::CarRange& range : mesh.ranges) {
        const auto indices = std::span<const std::uint32_t>(mesh.indices).subspan(range.draw.firstIndex, range.draw.indexCount);
        if (range.blockType != kPaintType || !range.draw.material.primitive.textured) {
          addLiveryFacets(mesh.vertices, indices, rest, others);
          continue;
        }
        const geometry::TextureKey& key = range.draw.material.texture;
        const std::uint32_t own = state->textures.at(key);
        const auto [sheet, fresh] = sheetOf.try_emplace(own, static_cast<std::uint32_t>(sheets.size()));
        if (fresh) {
          std::vector<LiverySheet> prints;
          for (const Made& design : designs) {
            const RenderTexture& white = design.whites.textures[design.white.levels[level][at].textures.at(key)];
            const RenderTexture& black = design.blacks.textures[design.black.levels[level][at].textures.at(key)];
            LiverySheet print{white.width, white.height, black.levels[0], std::vector<std::uint8_t>(white.levels[0].size()), {}};
            for (std::size_t i = 0; i < print.paint.size(); ++i) {
              std::uint32_t most = 0;
              for (unsigned c = 0; c < 3; ++c) {
                const std::uint32_t w = (white.levels[0][i] >> (8 * c)) & 0xFF, b = (black.levels[0][i] >> (8 * c)) & 0xFF;
                if (w > b) most = std::max(most, w - b);
              }
              print.paint[i] = static_cast<std::uint8_t>(most);
            }
            prints.push_back(std::move(print));
          }
          sheets.push_back(withoutPrints(prints));
          if (liveryDesign(car.livery->scheme) >= 0) sheets.back().own = pictures.textures[own].levels[0];
        }
        // A lid takes the paint where it lies shut, but no sticker, which would come apart when it opens.
        addLiveryTriangles(mesh.vertices, indices, rest, sheet->second, !rest.hinged, triangles);
        if (rest.hinged) addLiveryFacets(mesh.vertices, indices, rest, others);
      }
    }
    const LiveryPictures painted = paintSides(sheets, triangles, others, *car.livery, places);
    for (RenderCarState& state : car.car.levels[level]) {
      for (auto& [key, index] : state.textures) {
        const auto sheet = sheetOf.find(index);
        if (sheet == sheetOf.end()) continue;
        RenderTexture texture;
        texture.width = sheets[sheet->second].width;
        texture.height = sheets[sheet->second].height;
        texture.levels.push_back((secondLid(key) ? painted.second : painted.first)[sheet->second]);
        index = internCarTexture(pictures.textures, pictures.byHash, std::move(texture));
      }
    }
  }
  return core::done();
}

// The cars' textures, the cars side by side `threads` at a time and joined into the race's pool in the race's order (a car's own pictures first-seen in its own order, so the
// pool and every index in it are the same for every number of threads). The cars of a group wait for each other, so the pictures held at once are those of `threads` cars.
core::Status makeRenderCars(std::vector<PreparedCar>& prepared, RenderAssets& assets, unsigned threads) {
  TextureIndexByHash pool;  // the cars' textures by hash, to keep each picture once
  std::map<const SharedPicture*, std::uint32_t> placed;   // RR2 project: and the ready cars', by what they share
  const std::size_t group = std::max<std::size_t>(1, threads);
  for (std::size_t first = 0; first < prepared.size(); first += group) {
    const std::size_t count = std::min(group, prepared.size() - first);
    std::vector<CarPictures> pictures(count);
    std::vector<core::Status> made(count, core::done());
    std::vector<core::IndexRange> blocks;
    for (std::size_t k = 0; k < count; ++k) blocks.push_back({k, k + 1});
    core::runBlocks(blocks, [&](std::size_t, const core::IndexRange& block) {
      PreparedCar& car = prepared[first + block.begin];
      if (car.ready != nullptr) {
        pictures[block.begin].textures = car.ready->pictures;
        car.car = car.ready->car;
        return;
      }
      made[block.begin] = car.mod != nullptr ? makeModCarLevels(*car.mod, car.mod->paint.value_or(car.modPaint), car.modNumber, car.livery ? &*car.livery : nullptr, assets.carModels.at(car.car.model), car.car.model, assets, car.dropHidden, pictures[block.begin], car.car)
                                             : makeCarLevels(car.chains, assets.carModels.at(car.car.model), car.car.model, car.name, assets, pictures[block.begin], car.car);
      if (made[block.begin].ok() && car.mod == nullptr && car.livery) made[block.begin] = paintGameCar(car, assets.carModels.at(car.car.model), assets, pictures[block.begin]);
    });
    for (std::size_t k = 0; k < count; ++k) {
      if (!made[k].ok()) return made[k];
      std::vector<std::uint32_t> pooled;  // this car's picture number -> the pool's
      for (RenderTexture& texture : pictures[k].textures) {
        if (texture.shared == nullptr) {
          pooled.push_back(internCarTexture(assets.carTextures, pool, std::move(texture)));
          continue;
        }
        const auto [at, fresh] = placed.try_emplace(texture.shared.get(), static_cast<std::uint32_t>(assets.carTextures.size()));
        if (fresh) assets.carTextures.push_back(std::move(texture));
        pooled.push_back(at->second);
      }
      RenderCar& car = prepared[first + k].car;
      for (auto& level : car.levels) {
        for (RenderCarState& state : level) {
          for (auto& [key, index] : state.textures) index = pooled[index];
        }
      }
      assets.cars.push_back(std::move(car));
    }
  }
  return core::done();
}

// The pictures of the course's reflection file as the renderer holds them. `hasModeThree` says whether the file uploads mode 3's strip picture (the files of entries 261, 263, 265 and 267 do not): the game
// never draws mode 3 with such a file (a capture of the game's own draws, D2004: those files belong to the groups whose tables hold no mode 3 row), and `load::checkModeThreePicture` refuses a race that
// would, so `strips[3]` of a file without it is never read.
ReflectionPictures reflectionPicturesOf(const ReflectionSources& sources) {
  ReflectionPictures out;
  out.sky = expandCarTexture(sources.sky);
  for (std::size_t mode = 1; mode < kReflectionStripEntries; ++mode) out.strips[mode] = expandCarTexture(sources.strips[mode]);
  out.hasModeThree = sources.hasModeThree;
  return out;
}

}  // namespace

// 0x22BA20 selects both rows by time of day, independently of the direction of travel (COURSE_MODEL.md 12).
core::Outcome<RenderSun> readCourseSun(const ExecutableImage& image, const LightRelease& light, std::uint32_t group, std::uint32_t sub) {
  using Result = core::Outcome<RenderSun>;
  RenderSun sun;
  if (group >= 7 || sub >= 2) return Result::success(sun);
  ImageReader reader(image);
  for (std::uint32_t axis = 0; axis < 3; ++axis) {
    const std::uint32_t offset = sub * 16 + axis * 4;
    sun.position[axis] = reader.f32(light.sunPoints + offset);
    const auto channel = reader.u32(light.sunColours + offset);
    if (!reader.status().ok()) return Result::failure(reader.status().error);
    if (!std::isfinite(sun.position[axis]) || channel > 255) return Result::failure("invalid sun point or glare colour");
    sun.colour[axis] = static_cast<float>(channel);
  }
  sun.enabled = true;
  return Result::success(sun);
}

void RenderTextures::add(const geometry::TextureKey& key, RenderTexture texture) { textures_[key] = std::move(texture); }

const RenderTexture* RenderTextures::find(const geometry::TextureKey& key) const {
  const auto it = textures_.find(key);
  return it == textures_.end() ? nullptr : &it->second;
}

std::size_t MaterialTable::rowOf(const geometry::Material& material) {
  const auto it = index_.find(material);
  if (it != index_.end()) return it->second;
  rows_.push_back(material);
  index_.emplace(material, rows_.size() - 1);
  return rows_.size() - 1;
}

std::optional<std::size_t> MaterialTable::find(const geometry::Material& material) const {
  const auto it = index_.find(material);
  if (it == index_.end()) return std::nullopt;
  return it->second;
}

std::optional<std::uint32_t> carTextureIndex(const RenderCar& car, unsigned level, unsigned chainsPlayed, const geometry::TextureKey& key) {
  if (level >= car.levels.size()) return std::nullopt;
  for (const RenderCarState& at : car.levels[level]) {
    if (at.chainsPlayed != chainsPlayed) continue;
    const auto found = at.textures.find(key);
    if (found == at.textures.end()) return std::nullopt;
    return found->second;
  }
  return std::nullopt;
}

core::Outcome<RenderAssets> buildRenderAssets(GameFiles& game, const ExecutableImage& image, std::size_t courseEntryIndex, std::uint32_t courseGroup, std::span<const RaceCarRequest> cars,
                                              unsigned threads, std::span<const SceneryTypeRequest> scenery) {
  const ReleaseInfo& release = game.release();
  if (courseEntryIndex >= release.geometry.courseEntries.size()) {
    return failure("the course", "the release has " + std::to_string(release.geometry.courseEntries.size()) + " courses, not " + std::to_string(courseEntryIndex + 1));
  }
  RenderAssets assets;
  if (const core::Status course = liftRenderCourse(game, courseEntryIndex, threads, assets); !course.ok()) return core::Outcome<RenderAssets>::failure(course.error);
  const ModCourse* modCourse = activeModCourse();   // RR2 project: a mod course's scenery in place of the course's (assets/mod_course.h)
  if (modCourse != nullptr) {
    if (const core::Status made = applyModCourseScene(*modCourse, assets); !made.ok()) return core::Outcome<RenderAssets>::failure(made.error);
  }
  addCourseMaterials(assets);
  const auto placements = readPropPlacements(image, release, courseGroup);
  if (!placements.ok()) return failure("the props' places", placements.error);
  if (modCourse == nullptr) assets.course.propPlacements = placements.value;
  const auto packFile = game.archive().readUnpacked(release.entries.coursePackFirst + courseGroup);
  if (!packFile.ok()) return failure("the course pack", packFile.error);
  const auto pack = parseCoursePack(packFile.value, courseGroup);
  if (!pack.ok()) return failure("the course pack", pack.error);
  const std::uint32_t courseKey = release.geometry.courseEntries[courseEntryIndex] - release.entries.courseFileFirst;
  const auto sun = readCourseSun(image, release.light, courseGroup, courseKey % release.entries.coursesPerGroup);
  if (!sun.ok()) return failure("the course sun", sun.error);
  if (modCourse == nullptr || modCourse->sky.empty()) {
    assets.course.sun = sun.value;
  } else if (const auto own = modCourseSun(modCourse->folder)) {   // RR2 project: a mod course's own sky has its sun elsewhere, or none
    constexpr float kSunDistance = 30000.0f / geometry::kPositionUnit;   // as far as the skies' domes
    for (std::size_t axis = 0; axis < 3; ++axis) assets.course.sun.position[axis] = own->direction[axis] * kSunDistance;
    assets.course.sun.colour = own->colour;
    assets.course.sun.enabled = true;
  }
  const auto reflection = loadReflectionSources(game, image, courseKey);
  if (!reflection.ok()) return failure("the reflection pictures", reflection.error);
  assets.reflection = reflectionPicturesOf(reflection.value);
  const auto smoke = loadSmokePictures(game);
  if (!smoke.ok()) return failure("the smoke pictures", smoke.error);
  assets.smoke = {expandCarTexture(smoke.value.mask), expandCarTexture(smoke.value.layerOne), expandCarTexture(smoke.value.layerTwo)};
  const auto effects = readEffectWords(image, release);
  if (!effects.ok()) return failure("the effects' constants", effects.error);
  assets.effects = effects.value;
  if (const core::Status made = liftRenderScenery(game, courseGroup, scenery, threads, assets); !made.ok()) return core::Outcome<RenderAssets>::failure(made.error);
  if (modCourse != nullptr) {
    if (const core::Status made = applyModMovers(*modCourse, assets); !made.ok()) return core::Outcome<RenderAssets>::failure(made.error);
  }
  if (const core::Status made = addRenderCars(game, image, &pack.value, cars, threads, assets); !made.ok()) return core::Outcome<RenderAssets>::failure(made.error);
  return core::Outcome<RenderAssets>::success(std::move(assets));
}

core::Status addRenderReflectionSky(GameFiles& game, std::uint32_t entry, RenderAssets& assets) {
  const auto reflection = loadReflectionSourcesOfEntry(game, entry);
  if (!reflection.ok()) return core::failed(reflection.error);
  RenderTexture black;   // one transparent texel, as the strips are for a map with none
  black.width = black.height = 1;
  black.levels.push_back({0u});
  assets.reflection.sky = expandCarTexture(reflection.value.sky);
  assets.reflection.strips.fill(black);
  return core::done();
}

core::Status addRenderMenuReflection(GameFiles& game, RenderAssets& assets) {
  const ReflectionRelease& release = game.release().reflection;
  const auto car = loadChainFilePicture(game, release.menuCarEntry, release.menuTex0, "the menus' cars' reflection file");
  if (!car.ok()) return core::failed(car.error);
  const auto engine = loadChainFilePicture(game, release.menuEngineEntry, release.menuTex0, "the menus' engines' reflection file");
  if (!engine.ok()) return core::failed(engine.error);
  const auto award = loadChainFilePicture(game, release.menuAwardEntry, release.menuTex0, "the menus' awards' reflection file");
  if (!award.ok()) return core::failed(award.error);
  assets.menuReflection = {expandCarTexture(car.value), expandCarTexture(engine.value), expandCarTexture(award.value)};
  return core::done();
}

core::Status addRenderTurntableSweep(GameFiles& game, RenderAssets& assets) {
  const ReflectionRelease& release = game.release().reflection;
  const auto sweep = loadChainFilePicture(game, release.turntableSweepEntry, release.turntableSweepTex0, "the turntable's sweep picture");
  if (!sweep.ok()) return core::failed(sweep.error);
  assets.turntableSweep = expandCarTexture(sweep.value);
  return core::done();
}

core::Status addRenderCars(GameFiles& game, const ExecutableImage& image, const CoursePack* pack, std::span<const RaceCarRequest> cars, unsigned threads, RenderAssets& assets) {
  const ReleaseInfo& release = game.release();
  const auto lod = geometry::readCarLodTables(game.files(), release);
  if (!lod.ok()) return core::failed("the level-of-detail tables: " + lod.error);
  assets.carLod = lod.value;
  const auto facing = readWheelFacingPoints(image, release);
  if (!facing.ok()) return core::failed("the wheels' facing points: " + facing.error);
  assets.wheelFacing = facing.value;
  const auto hinges = readCarExtraHinges(image, release);
  if (!hinges.ok()) return core::failed("the extra pieces' hinges: " + hinges.error);
  assets.carExtraHinges = hinges.value;
  std::vector<PreparedCar> prepared(cars.size());
  const bool liveries = std::any_of(cars.begin(), cars.end(), [](const RaceCarRequest& car) { return car.livery.has_value(); });
  std::map<std::int32_t, geometry::CarModel> bases;
  for (std::size_t n = 0; n < cars.size(); ++n) {
    if (const core::Status car = prepareRenderCar(game, image, pack, n, cars[n], liveries, assets, bases, prepared[n]); !car.ok()) return car;
    prepared[n].ready = cars[n].ready;
  }
  return makeRenderCars(prepared, assets, threads);
}

}  // namespace kamata::assets
