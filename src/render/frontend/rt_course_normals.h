#pragma once
// RT lighting L2a, piece 1: the course's vertex normals, made once at load (docs/status/rt/l1.md section 3; the game's course meshes carry a zero normal). Area-weighted, welded by exact position across every block, and split at
// a crease (`kRtCreaseCosine`). The course's strips keep the game's alternating winding, so the sign of a face's normal is not known: the normals are used as **lines** (a normal and its negative are the same), every face at
// a position is aligned to the first one before it is added, and the bake is two-sided (one light value for the side the stored normal points to, one for the other). Plain data, no graphics API.
//
// A mesh vertex holds one normal. The positions are welded across meshes (a block's seam keeps one smoothing group), but the vertices are not duplicated (the scene and its hash stay as they are): a vertex whose own faces
// straddle a crease takes the smoothing group of the largest of its faces by area, and is counted in `straddlingVertices` (the stats are logged at load).
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "render/frontend/scene.h"

namespace kamata::render {

struct CourseNormalStats {
  std::uint64_t vertices = 0;             // the vertices of the meshes that were given normals
  std::uint64_t weldedPositions = 0;
  std::uint64_t splitPositions = 0;       // positions whose faces fall in more than one smoothing group
  std::uint64_t straddlingVertices = 0;   // vertices whose own faces fall in more than one group (they take the largest's)
  std::uint64_t triangles = 0;
  std::uint64_t degenerateTriangles = 0;
  std::uint64_t trees = 0;                // the trees of crossed cards (rt_foliage.h)
};

// Where the bake looks for a vertex's light: not at the vertex alone (a course's vertices are a road's width apart: a light taken at single points and drawn as a line between them makes blocks and hard bands of a bridge's
// shade, and a vertex in the corner of a road and a wall is dark whatever lies beside it) but at `kPoints` points spread over the faces that meet in it, denser near it. The vertices of one place and one normal share a set, so
// two strips that meet have the same light, and so nearly do the vertices of two blocks across their seam.
struct CourseSamplePoints {
  static constexpr std::uint32_t kPoints = 16;                 // rt_layout.h `RT_BAKE_POINTS`
  static constexpr std::uint32_t kNone = 0xFFFFFFFFu;
  static constexpr std::uint32_t kOneLight = 0x40000000u;      // in a vertex's set: both sides of the surface take the light of the normal's side (a tree of crossed cards, rt_foliage.h)
  std::vector<std::vector<std::uint32_t>> setOfMesh;           // by MeshId: each vertex's set (kNone: a vertex no lit face uses; empty: not a mesh of the course)
  std::vector<std::uint32_t> offsets;                          // two words a point: the offset from the vertex as three halves, and the seed of the set's rays (x | y << 16, z | seed << 16)
  std::vector<std::uint8_t> treeMaterial;                      // by MaterialId: 1 where the material shows trees of crossed cards
  std::uint32_t sets() const { return static_cast<std::uint32_t>(offsets.size() / (kPoints * 2)); }
};

// The core: unit normals for `positions`, given the triangles as indices into them (3 to a triangle); a position no non-degenerate triangle uses gets (0, 0, 0). `positions` holds each mesh vertex of the set; equal
// positions (bit for bit) are welded. The signs agree over a triangle wherever the surface lets them (a pixel then tells its side from the interpolated normal). Deterministic: the order of the triangles is the only order used.
// `setOfVertex` and `offsets` (optional, together): the sample points, `CourseSamplePoints` for the vertices as given.
std::vector<std::array<float, 3>> weldedVertexNormals(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> triangleIndices, float creaseCosine, CourseNormalStats* stats = nullptr,
                                                     std::vector<std::uint32_t>* setOfVertex = nullptr, std::vector<std::uint32_t>* offsets = nullptr);

// Sets `SceneVertex::normal` of every vertex of the course's meshes (`scene.courseBlocks`): the triangles of the items that are not billboards (a billboard's `normal` is its corner offset: it stays). A vertex of a billboard-only
// range, or of no triangle, keeps the zero normal. Returns the stats. Call it once, before the scene is uploaded (the vertices are copied there).
CourseNormalStats addCourseNormals(Scene& scene, float creaseCosine, CourseSamplePoints* points = nullptr);

}  // namespace kamata::render
