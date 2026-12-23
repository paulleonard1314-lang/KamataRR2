#include "render/frontend/rt_course_normals.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

#include "render/frontend/rt_foliage.h"

namespace kamata::render {

namespace {

struct PositionKey {
  std::uint32_t bits[3];
  bool operator==(const PositionKey& o) const { return bits[0] == o.bits[0] && bits[1] == o.bits[1] && bits[2] == o.bits[2]; }
};
struct PositionHash {
  std::size_t operator()(const PositionKey& k) const {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (std::uint32_t b : k.bits) {
      h ^= b;
      h *= 0x100000001b3ull;
      h ^= h >> 29;
    }
    return static_cast<std::size_t>(h);
  }
};

struct Vec3 {
  float x = 0, y = 0, z = 0;
};
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float lengthOf(Vec3 a) { return std::sqrt(dot(a, a)); }

// One smoothing group at a welded position: the sum of its faces' area-weighted normals, each aligned to the sign the group started with.
struct Group {
  Vec3 sum;
  float area = 0.0f;   // the faces' summed weight (twice the area)
};


// The vertices welded by exact position: `weld[v]` is the welded position index of vertex v.
struct Welding {
  std::vector<std::uint32_t> weld;
  std::uint32_t count = 0;
};

Welding weldByPosition(std::span<const std::array<float, 3>> positions) {
  const std::size_t vertexCount = positions.size();
  Welding result;
  result.weld.resize(vertexCount);
  std::unordered_map<PositionKey, std::uint32_t, PositionHash> byPosition;
  byPosition.reserve(vertexCount);
  std::uint32_t welded = 0;
  for (std::size_t v = 0; v < vertexCount; ++v) {
    PositionKey key;
    std::memcpy(key.bits, positions[v].data(), sizeof key.bits);
    const auto [at, inserted] = byPosition.emplace(key, welded);
    if (inserted) ++welded;
    result.weld[v] = at->second;
  }
  result.count = welded;
  return result;
}

// Each triangle's area-weighted normal (twice the area long), and its corners listed by welded position, in the triangles' order.
struct Faces {
  std::vector<Vec3> normal;
  std::vector<bool> usable;
  std::vector<std::uint32_t> cornersOfPosition;   // start of each welded position's corners in `corners` (welded + 1 entries)
  std::vector<std::uint32_t> corners;             // (triangle * 3 + corner)
};

Faces collectFaces(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> triangleIndices, const Welding& welding, CourseNormalStats& local) {
  const std::size_t vertexCount = positions.size();
  const std::size_t triangleCount = triangleIndices.size() / 3;
  const std::uint32_t welded = welding.count;
  Faces faces;
  faces.normal.resize(triangleCount);
  faces.usable.assign(triangleCount, false);
  faces.cornersOfPosition.assign(welded + 1, 0);
  for (std::size_t t = 0; t < triangleCount; ++t) {
    const std::uint32_t i0 = triangleIndices[t * 3], i1 = triangleIndices[t * 3 + 1], i2 = triangleIndices[t * 3 + 2];
    if (i0 >= vertexCount || i1 >= vertexCount || i2 >= vertexCount) continue;
    const Vec3 a{positions[i0][0], positions[i0][1], positions[i0][2]}, b{positions[i1][0], positions[i1][1], positions[i1][2]}, c{positions[i2][0], positions[i2][1], positions[i2][2]};
    const Vec3 n = cross(b - a, c - a);
    if (!(lengthOf(n) > 1e-9f)) {
      ++local.degenerateTriangles;
      continue;
    }
    faces.normal[t] = n;
    faces.usable[t] = true;
    for (std::size_t k = 0; k < 3; ++k) ++faces.cornersOfPosition[welding.weld[triangleIndices[t * 3 + k]] + 1];
  }
  for (std::size_t p = 0; p < welded; ++p) faces.cornersOfPosition[p + 1] += faces.cornersOfPosition[p];
  faces.corners.resize(faces.cornersOfPosition[welded]);
  std::vector<std::uint32_t> fill(faces.cornersOfPosition.begin(), faces.cornersOfPosition.end() - 1);
  for (std::size_t t = 0; t < triangleCount; ++t) {
    if (!faces.usable[t]) continue;
    for (std::size_t k = 0; k < 3; ++k) faces.corners[fill[welding.weld[triangleIndices[t * 3 + k]]]++] = static_cast<std::uint32_t>(t * 3 + k);
  }
  return faces;
}

// The smoothing groups of each position: a face joins the first group its normal (as a line) is within the crease of, added with the sign that agrees with the group's; else it starts one. `groupOfCorner` is the
// group (an index into `groups`) of each triangle corner.
struct Grouping {
  std::vector<Group> groups;
  std::vector<std::uint32_t> groupOfCorner;
};

Grouping buildGroups(const Faces& faces, std::uint32_t welded, std::size_t triangleCount, float creaseCosine, CourseNormalStats& local) {
  Grouping grouping;
  std::vector<Group>& groups = grouping.groups;
  grouping.groupOfCorner.assign(triangleCount * 3, 0xFFFFFFFFu);
  for (std::uint32_t p = 0; p < welded; ++p) {
    const std::size_t first = groups.size();
    for (std::uint32_t e = faces.cornersOfPosition[p]; e < faces.cornersOfPosition[p + 1]; ++e) {
      const std::uint32_t triangle = faces.corners[e] / 3;
      const Vec3 n = faces.normal[triangle];
      const float weight = lengthOf(n);
      std::size_t joined = groups.size();
      float sign = 1.0f;
      for (std::size_t g = first; g < groups.size(); ++g) {
        const float along = dot(n, groups[g].sum);
        const float cosine = std::fabs(along) / (weight * lengthOf(groups[g].sum));
        if (cosine >= creaseCosine) {
          joined = g;
          sign = along < 0.0f ? -1.0f : 1.0f;
          break;
        }
      }
      if (joined == groups.size()) groups.emplace_back();
      Group& group = groups[joined];
      group.sum.x += sign * n.x;
      group.sum.y += sign * n.y;
      group.sum.z += sign * n.z;
      group.area += weight;
      grouping.groupOfCorner[faces.corners[e]] = static_cast<std::uint32_t>(joined);
    }
    if (groups.size() - first > 1) ++local.splitPositions;
  }
  return grouping;
}

// Turns the groups so that those that meet in a triangle agree on its side: from each group not yet reached, over the triangles, in their order. A surface that cannot agree (one that closes on itself turned over) keeps what
// the first way there gave it.
void agreeOnSigns(const Faces& faces, Grouping& grouping, std::size_t triangleCount) {
  std::vector<std::uint32_t> start(grouping.groups.size() + 1, 0);
  for (const std::uint32_t g : grouping.groupOfCorner) {
    if (g != 0xFFFFFFFFu) ++start[g + 1];
  }
  for (std::size_t g = 0; g < grouping.groups.size(); ++g) start[g + 1] += start[g];
  std::vector<std::uint32_t> triangleOf(start.back());
  std::vector<std::uint32_t> fill(start.begin(), start.end() - 1);
  for (std::size_t c = 0; c < triangleCount * 3; ++c) {
    if (grouping.groupOfCorner[c] != 0xFFFFFFFFu) triangleOf[fill[grouping.groupOfCorner[c]]++] = static_cast<std::uint32_t>(c / 3);
  }
  std::vector<bool> reached(grouping.groups.size(), false);
  std::vector<std::uint32_t> queue;
  for (std::uint32_t seed = 0; seed < grouping.groups.size(); ++seed) {
    if (reached[seed]) continue;
    reached[seed] = true;
    queue.assign(1, seed);
    for (std::size_t at = 0; at < queue.size(); ++at) {
      const std::uint32_t from = queue[at];
      for (std::uint32_t e = start[from]; e < start[from + 1]; ++e) {
        const Vec3 face = faces.normal[triangleOf[e]];
        const bool along = dot(face, grouping.groups[from].sum) >= 0.0f;
        for (std::size_t k = 0; k < 3; ++k) {
          const std::uint32_t to = grouping.groupOfCorner[std::size_t{triangleOf[e]} * 3 + k];
          if (to == 0xFFFFFFFFu || reached[to]) continue;
          reached[to] = true;
          Vec3& sum = grouping.groups[to].sum;
          if ((dot(face, sum) >= 0.0f) != along) sum = {-sum.x, -sum.y, -sum.z};
          queue.push_back(to);
        }
      }
    }
  }
}

// A float as a half (rounded to nearest; what is below a half's normal range is zero, an offset that small being none).
std::uint32_t halfOf(float value) {
  std::uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof bits);
  const std::uint32_t sign = (bits >> 16) & 0x8000u;
  const std::uint32_t rounded = (bits & 0x7FFFFFFFu) + 0x1000u;
  if (rounded < 0x38800000u) return sign;
  return sign | std::min((rounded - 0x38000000u) >> 13, 0x7BFFu);
}

// The welded places by cell of a grid `kSeamReach` wide. The course's blocks do not share the vertices of the seam between them: the next block's are one to thirteen units away.
constexpr float kSeamReach = 14.0f;
constexpr float kSeamStep = 8.5f;   // ... and no more than this off the surface (the blocks of the road overlap, one 5 to 8 units under the other)

struct PlaceGrid {
  std::unordered_map<PositionKey, std::vector<std::uint32_t>, PositionHash> cells;
  std::vector<Vec3> at;   // each place's position

  static PositionKey cellOf(Vec3 p, int dx, int dy, int dz) {
    const auto axis = [](float v, int d) { return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::floor(v / kSeamReach)) + d); };
    return {{axis(p.x, dx), axis(p.y, dy), axis(p.z, dz)}};
  }
  PlaceGrid(std::span<const std::array<float, 3>> positions, const Welding& welding) : at(welding.count) {
    std::vector<bool> seen(welding.count, false);
    cells.reserve(welding.count);
    for (std::size_t v = 0; v < positions.size(); ++v) {
      const std::uint32_t place = welding.weld[v];
      if (seen[place]) continue;
      seen[place] = true;
      at[place] = {positions[v][0], positions[v][1], positions[v][2]};
      cells[cellOf(at[place], 0, 0, 0)].push_back(place);
    }
  }
  // The places that are one with `place` on the surface of normal `n`: itself, and those across a seam.
  void around(std::uint32_t place, Vec3 n, std::vector<std::uint32_t>& out) const {
    out.clear();
    const Vec3 p = at[place];
    for (int dz = -1; dz <= 1; ++dz) {
      for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
          const auto found = cells.find(cellOf(p, dx, dy, dz));
          if (found == cells.end()) continue;
          for (const std::uint32_t other : found->second) {
            const Vec3 d = at[other] - p;
            if (dot(d, d) <= kSeamReach * kSeamReach && std::fabs(dot(d, n)) <= kSeamStep) out.push_back(other);
          }
        }
      }
    }
  }
};

// The bake's sample points (`CourseSamplePoints`): a set for each place and normal, over the faces of the place, and of the places across a seam, within the crease of the normal. A point's share of a face follows the vertex's own weight in it (its barycentric
// coordinate, which is what the vertex's light counts for there), drawn a quarter of the way in towards the vertex.
void placeSamplePoints(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> triangleIndices, const std::vector<std::array<float, 3>>& normals, const Welding& welding, const Faces& faces, float creaseCosine,
                       std::vector<std::uint32_t>& setOfVertex, std::vector<std::uint32_t>& offsets) {
  constexpr std::uint32_t kPoints = CourseSamplePoints::kPoints;
  setOfVertex.assign(positions.size(), CourseSamplePoints::kNone);
  offsets.clear();
  struct Made {
    std::uint32_t vertex, next;
  };
  std::vector<Made> made;                                                              // the sets, chained by place
  std::vector<std::uint32_t> firstOfPlace(welding.count, CourseSamplePoints::kNone);
  const PlaceGrid grid(positions, welding);
  std::vector<std::uint32_t> places, corners;
  std::vector<float> upTo;
  for (std::size_t v = 0; v < positions.size(); ++v) {
    const Vec3 n{normals[v][0], normals[v][1], normals[v][2]};
    if (dot(n, n) < 0.25f) continue;
    const std::uint32_t place = welding.weld[v];
    std::uint32_t set = firstOfPlace[place];
    while (set != CourseSamplePoints::kNone && normals[made[set].vertex] != normals[v]) set = made[set].next;
    if (set != CourseSamplePoints::kNone) {
      setOfVertex[v] = set;
      continue;
    }
    corners.clear();
    upTo.clear();
    grid.around(place, n, places);
    for (const std::uint32_t near : places) {
      for (std::uint32_t e = faces.cornersOfPosition[near]; e < faces.cornersOfPosition[near + 1]; ++e) {
        const Vec3 face = faces.normal[faces.corners[e] / 3];
        if (std::fabs(dot(face, n)) >= creaseCosine * lengthOf(face)) corners.push_back(faces.corners[e]);
      }
    }
    if (corners.empty()) continue;
    std::sort(corners.begin(), corners.end());   // (the two sides of a seam list the same faces in the same order, and so have the same points and, by `seed`, the same rays)
    float area = 0.0f;
    std::uint32_t seed = 0;
    for (const std::uint32_t corner : corners) {
      area += lengthOf(faces.normal[corner / 3]);
      upTo.push_back(area);
      seed = (seed ^ corner) * 0x01000193u;
    }
    seed = (seed ^ (seed >> 16)) & 0xFFFFu;
    set = static_cast<std::uint32_t>(made.size());
    made.push_back({static_cast<std::uint32_t>(v), firstOfPlace[place]});
    firstOfPlace[place] = set;
    setOfVertex[v] = set;
    const Vec3 p{positions[v][0], positions[v][1], positions[v][2]};
    std::size_t at = 0;
    for (std::uint32_t k = 0; k < kPoints; ++k) {
      const float share = area * (static_cast<float>(k) + 0.5f) / static_cast<float>(kPoints);
      while (at + 1 < corners.size() && upTo[at] < share) ++at;
      const std::size_t triangle = corners[at] / 3, corner = corners[at] % 3;
      const auto cornerAt = [&](std::size_t c) {
        const std::array<float, 3>& q = positions[triangleIndices[triangle * 3 + c % 3]];
        return Vec3{q[0], q[1], q[2]} - p;
      };
      const Vec3 a = cornerAt(corner), b = cornerAt(corner + 1) - a, c = cornerAt(corner + 2) - a;
      const float u = std::fmod((static_cast<float>(k) + 0.5f) * 0.61803399f, 1.0f);
      const float w = static_cast<float>(((k & 1u) << 3) | ((k & 2u) << 1) | ((k & 4u) >> 1) | ((k & 8u) >> 3)) / 16.0f + 1.0f / 32.0f;
      const float away = 0.75f * (0.5f + std::sin(std::asin(1.0f - 2.0f * u) / 3.0f));   // (the inverse of 3 x^2 - 2 x^3: the weight times the length of the line of that weight)
      const float x = a.x + away * (b.x + (c.x - b.x) * w), y = a.y + away * (b.y + (c.y - b.y) * w), z = a.z + away * (b.z + (c.z - b.z) * w);
      offsets.push_back(halfOf(x) | (halfOf(y) << 16));
      offsets.push_back(halfOf(z) | (seed << 16));
    }
  }
}

// The vertices of the trees (`trees`, over `triangles`): the normal of a round body, and a set of points just outside the tree on that side, from which no ray meets the tree's own cards.
void lightTreesAsBodies(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> triangles, const CourseTrees& trees, std::vector<std::array<float, 3>>& normals, std::vector<std::uint32_t>& setOfVertex,
                        std::vector<std::uint32_t>& offsets) {
  constexpr std::uint32_t kPoints = CourseSamplePoints::kPoints;
  std::vector<std::vector<std::uint32_t>> verticesOf(trees.trees.size());
  for (std::size_t t = 0; t < trees.treeOfTriangle.size(); ++t) {
    if (trees.treeOfTriangle[t] == CourseTrees::kNone) continue;
    for (std::size_t k = 0; k < 3; ++k) verticesOf[trees.treeOfTriangle[t]].push_back(triangles[t * 3 + k]);
  }
  std::vector<std::array<float, 3>> corners;
  for (std::size_t tree = 0; tree < verticesOf.size(); ++tree) {
    std::vector<std::uint32_t>& vertices = verticesOf[tree];
    std::sort(vertices.begin(), vertices.end());
    vertices.erase(std::unique(vertices.begin(), vertices.end()), vertices.end());
    corners.clear();
    for (const std::uint32_t v : vertices) corners.push_back(positions[v]);
    const std::uint32_t seed = static_cast<std::uint32_t>(tree * 0x9E3779B1u) >> 16;   // (one seed a tree: its cards draw the same rays)
    for (const std::uint32_t v : vertices) {
      const TreeVertexLight light = treeVertexLight(trees.trees[tree], positions[v], corners);
      const Vec3 n{light.normal[0], light.normal[1], light.normal[2]};
      const Vec3 side = cross(n, {0.0f, 0.0f, 1.0f}), other = cross(n, side);   // (n leans up at least 36 degrees, so it is never along z)
      normals[v] = light.normal;
      setOfVertex[v] = static_cast<std::uint32_t>(offsets.size() / (kPoints * 2)) | CourseSamplePoints::kOneLight;
      for (std::uint32_t k = 0; k < kPoints; ++k) {   // a disc on the plane that touches the tree
        const float r = 0.4f * trees.trees[tree].reach * std::sqrt((static_cast<float>(k) + 0.5f) / static_cast<float>(kPoints)), turn = 2.39996323f * static_cast<float>(k);
        const float s = r * std::cos(turn), o = r * std::sin(turn);
        offsets.push_back(halfOf(n.x * light.clear + side.x * s + other.x * o) | (halfOf(n.y * light.clear + side.y * s + other.y * o) << 16));
        offsets.push_back(halfOf(n.z * light.clear + side.z * s + other.z * o) | (seed << 16));
      }
    }
  }
}

// Each vertex takes the group that holds the most of its own faces' area.
std::vector<std::array<float, 3>> pickVertexNormals(std::span<const std::uint32_t> triangleIndices, std::size_t vertexCount, const Faces& faces, const Grouping& grouping, CourseNormalStats& local) {
  struct Tally {
    std::uint32_t group;
    float area;
  };
  const std::size_t triangleCount = triangleIndices.size() / 3;
  std::vector<std::uint32_t> cornersOfVertex(vertexCount + 1, 0);
  for (std::size_t t = 0; t < triangleCount; ++t) {
    if (!faces.usable[t]) continue;
    for (std::size_t k = 0; k < 3; ++k) ++cornersOfVertex[triangleIndices[t * 3 + k] + 1];
  }
  for (std::size_t v = 0; v < vertexCount; ++v) cornersOfVertex[v + 1] += cornersOfVertex[v];
  std::vector<std::uint32_t> vertexCorners(cornersOfVertex[vertexCount]);
  {
    std::vector<std::uint32_t> fill(cornersOfVertex.begin(), cornersOfVertex.end() - 1);
    for (std::size_t t = 0; t < triangleCount; ++t) {
      if (!faces.usable[t]) continue;
      for (std::size_t k = 0; k < 3; ++k) vertexCorners[fill[triangleIndices[t * 3 + k]]++] = static_cast<std::uint32_t>(t * 3 + k);
    }
  }
  std::vector<std::array<float, 3>> normals(vertexCount, std::array<float, 3>{0.0f, 0.0f, 0.0f});
  std::vector<Tally> tally;
  for (std::size_t v = 0; v < vertexCount; ++v) {
    tally.clear();
    for (std::uint32_t e = cornersOfVertex[v]; e < cornersOfVertex[v + 1]; ++e) {
      const std::uint32_t corner = vertexCorners[e];
      const std::uint32_t group = grouping.groupOfCorner[corner];
      const float weight = lengthOf(faces.normal[corner / 3]);
      auto found = std::find_if(tally.begin(), tally.end(), [&](const Tally& x) { return x.group == group; });
      if (found == tally.end()) tally.push_back({group, weight});
      else found->area += weight;
    }
    if (tally.empty()) continue;
    if (tally.size() > 1) ++local.straddlingVertices;
    std::size_t best = 0;
    for (std::size_t i = 1; i < tally.size(); ++i) {
      if (tally[i].area > tally[best].area) best = i;   // (a tie keeps the first: the triangles' order)
    }
    const Vec3 s = grouping.groups[tally[best].group].sum;
    const float length = lengthOf(s);
    if (length > 0.0f) normals[v] = {s.x / length, s.y / length, s.z / length};
  }
  return normals;
}

}  // namespace

std::vector<std::array<float, 3>> weldedVertexNormals(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> triangleIndices, float creaseCosine, CourseNormalStats* stats, std::vector<std::uint32_t>* setOfVertex,
                                                     std::vector<std::uint32_t>* offsets) {
  const std::size_t vertexCount = positions.size();
  const std::size_t triangleCount = triangleIndices.size() / 3;
  CourseNormalStats local;
  local.vertices = vertexCount;
  local.triangles = triangleCount;

  const Welding welding = weldByPosition(positions);
  local.weldedPositions = welding.count;
  const Faces faces = collectFaces(positions, triangleIndices, welding, local);
  Grouping grouping = buildGroups(faces, welding.count, triangleCount, creaseCosine, local);
  agreeOnSigns(faces, grouping, triangleCount);
  std::vector<std::array<float, 3>> normals = pickVertexNormals(triangleIndices, vertexCount, faces, grouping, local);
  if (setOfVertex != nullptr && offsets != nullptr) placeSamplePoints(positions, triangleIndices, normals, welding, faces, creaseCosine, *setOfVertex, *offsets);
  if (stats != nullptr) *stats = local;
  return normals;
}

CourseNormalStats addCourseNormals(Scene& scene, float creaseCosine, CourseSamplePoints* points) {
  // The course's meshes in the order the blocks name them (each mesh once), their vertices one after the other.
  std::vector<std::size_t> meshes;
  std::vector<std::uint32_t> firstVertex(scene.meshes.size(), 0xFFFFFFFFu);
  std::uint32_t total = 0;
  for (const std::array<MeshDraws, 2>& block : scene.courseBlocks) {
    for (const MeshDraws& pass : block) {
      const auto mesh = static_cast<std::size_t>(pass.mesh);
      if (mesh >= scene.meshes.size() || firstVertex[mesh] != 0xFFFFFFFFu) continue;
      firstVertex[mesh] = total;
      total += static_cast<std::uint32_t>(scene.meshes[mesh].vertices.size());
      meshes.push_back(mesh);
    }
  }
  std::vector<std::array<float, 3>> positions;
  positions.reserve(total);
  for (std::size_t mesh : meshes) {
    for (const SceneVertex& v : scene.meshes[mesh].vertices) positions.push_back({v.position[0], v.position[1], v.position[2]});
  }
  // The triangles of the items that are not billboards, each triangle of a mesh once.
  std::vector<std::uint32_t> triangles, pictures, materials;   // (each triangle's cut-out picture, or none, and its material)
  std::vector<std::vector<bool>> seen(scene.meshes.size());
  std::vector<bool> cutOut(scene.materials.size(), false);
  if (points != nullptr) {
    for (std::size_t m = 0; m < scene.materials.size(); ++m) cutOut[m] = showsCutOut(scene, scene.materials[m]);
  }
  for (const std::array<MeshDraws, 2>& block : scene.courseBlocks) {
    for (const MeshDraws& pass : block) {
      const auto mesh = static_cast<std::size_t>(pass.mesh);
      if (mesh >= scene.meshes.size()) continue;
      const SceneMesh& m = scene.meshes[mesh];
      if (seen[mesh].empty()) seen[mesh].assign(m.indices.size() / 3, false);
      for (const MeshItem& item : pass.items) {
        if (item.indexCount < 3 || scene.materials[static_cast<std::size_t>(item.material)].billboard) continue;
        for (std::uint32_t i = item.firstIndex; i + 2 < item.firstIndex + item.indexCount && i + 2 < m.indices.size(); i += 3) {
          if (seen[mesh][i / 3]) continue;
          seen[mesh][i / 3] = true;
          for (std::uint32_t k = 0; k < 3; ++k) triangles.push_back(firstVertex[mesh] + m.indices[i + k]);
          const auto material = static_cast<std::size_t>(item.material);
          pictures.push_back(cutOut[material] ? static_cast<std::uint32_t>(scene.materials[material].texture) : CourseTrees::kNone);
          materials.push_back(static_cast<std::uint32_t>(material));
        }
      }
    }
  }
  CourseNormalStats stats;
  std::vector<std::uint32_t> setOfVertex;
  std::vector<std::array<float, 3>> normals = weldedVertexNormals(positions, triangles, creaseCosine, &stats, points != nullptr ? &setOfVertex : nullptr, points != nullptr ? &points->offsets : nullptr);
  if (points != nullptr) {
    const CourseTrees trees = findCrossedCards(positions, triangles, pictures);
    stats.trees = trees.trees.size();
    points->treeMaterial.assign(scene.materials.size(), 0);
    for (std::size_t t = 0; t < trees.treeOfTriangle.size(); ++t) {
      if (trees.treeOfTriangle[t] != CourseTrees::kNone) points->treeMaterial[materials[t]] = 1;
    }
    lightTreesAsBodies(positions, triangles, trees, normals, setOfVertex, points->offsets);
    points->setOfMesh.assign(scene.meshes.size(), {});
    for (const std::size_t mesh : meshes) {
      const auto first = setOfVertex.begin() + static_cast<std::ptrdiff_t>(firstVertex[mesh]);
      points->setOfMesh[mesh].assign(first, first + static_cast<std::ptrdiff_t>(scene.meshes[mesh].vertices.size()));
    }
  }
  // Only a vertex that a non-billboard triangle uses is written (a billboard's `normal` is its corner's offset).
  std::vector<bool> used(total, false);
  for (std::uint32_t index : triangles) used[index] = true;
  for (std::size_t mesh : meshes) {
    std::vector<SceneVertex>& vertices = scene.meshes[mesh].vertices;
    for (std::size_t v = 0; v < vertices.size(); ++v) {
      const std::uint32_t at = firstVertex[mesh] + static_cast<std::uint32_t>(v);
      if (!used[at]) continue;
      for (std::size_t k = 0; k < 3; ++k) vertices[v].normal[k] = normals[at][k];
    }
  }
  return stats;
}

}  // namespace kamata::render
