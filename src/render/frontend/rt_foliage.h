#pragma once
// RT lighting: the trees of a course made of flat cards that cross (the RR2 courses': two to six upright pictures of the same tree through one another). Lit as what they are, each card has the light of its own side and the
// shadow of the others, and the tree reads as a folded box. Found here once at load, so that the bake lights each as one round body (`treeVertexLight`) and the headlights' pass takes no shadow of a tree on itself.
// Kamata's, not the game's. Plain data, no graphics API.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace kamata::render {

struct Scene;
struct Material;

struct TreeBody {
  float centre[3] = {};
  float reach = 0.0f;   // from the centre to the farthest corner, on the level
};

struct CourseTrees {
  static constexpr std::uint32_t kNone = 0xFFFFFFFFu;
  std::vector<std::uint32_t> treeOfTriangle;   // an index into `trees`, or kNone
  std::vector<TreeBody> trees;
};

// The trees among `triangles` (three indices into `positions` each). `pictureOfTriangle` names the cut-out picture a triangle shows (kNone: it shows none); only cards of one picture make a tree. A card is a flat, upright
// piece no more than four times as wide as high; two are of one tree where they cross well inside both, at 17 degrees or more. The picture's other flat pieces inside a tree (a crown's level cards) are the tree's too.
CourseTrees findCrossedCards(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> triangles, std::span<const std::uint32_t> pictureOfTriangle);

// Whether a course material shows a cut-out picture: it runs under an alpha test and a good part of the picture is clear.
bool showsCutOut(const Scene& scene, const Material& material);

// Where a vertex of a tree takes its light: the normal of a round body there (never downwards: y is down), and how far along it the ray must start to be outside every card of the tree (`corners`: the tree's vertices).
struct TreeVertexLight {
  std::array<float, 3> normal{};
  float clear = 0.0f;
};
TreeVertexLight treeVertexLight(const TreeBody& tree, const std::array<float, 3>& at, std::span<const std::array<float, 3>> corners);

}  // namespace kamata::render
