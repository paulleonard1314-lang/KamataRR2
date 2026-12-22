#include "render/frontend/rt_foliage.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <tuple>

#include "render/frontend/scene.h"

namespace kamata::render {

namespace {

constexpr float kFlatCosine = 0.97f;       // two triangles that share an edge are one card within this
constexpr float kUprightSine = 0.6f;       // a card's normal is no steeper than this
constexpr float kWidestOfHeight = 4.0f;    // wider ones are fences and hedgerows
constexpr float kLeastCrossSine = 0.3f;
constexpr float kInside = 0.15f;           // the cards cross at least this share of their width from their ends
constexpr float kMostUnequalWidth = 2.0f;
constexpr float kLeastSharedHeight = 0.5f;
constexpr float kLeastClearShare = 0.08f;
constexpr float kTreeUp = 0.6f;            // the round body's normal: this much up against `kTreeOut` outwards at its edge
constexpr float kTreeOut = 0.8f;
constexpr float kClearOfTree = 2.0f;

struct Card {
  std::uint32_t picture = 0;
  bool upright = false;
  float from[2] = {}, along[2] = {}, width = 0.0f;   // on the level (x, z): an end, the unit direction to the other
  float top = 0.0f, bottom = 0.0f;
  float mid[3] = {};
};

std::uint32_t rootOf(std::vector<std::uint32_t>& parent, std::uint32_t i) {
  while (parent[i] != i) i = parent[i] = parent[parent[i]];
  return i;
}
void join(std::vector<std::uint32_t>& parent, std::uint32_t a, std::uint32_t b) {
  a = rootOf(parent, a), b = rootOf(parent, b);
  parent[std::max(a, b)] = std::min(a, b);
}

bool cross(const Card& a, const Card& b) {
  if (std::min(a.bottom, b.bottom) - std::max(a.top, b.top) < kLeastSharedHeight * std::min(a.bottom - a.top, b.bottom - b.top)) return false;
  if (a.width > kMostUnequalWidth * b.width || b.width > kMostUnequalWidth * a.width) return false;
  const float sine = a.along[0] * b.along[1] - a.along[1] * b.along[0];
  if (std::fabs(sine) < kLeastCrossSine) return false;
  const float dx = b.from[0] - a.from[0], dz = b.from[1] - a.from[1];
  const float onA = (dx * b.along[1] - dz * b.along[0]) / sine / a.width, onB = (dx * a.along[1] - dz * a.along[0]) / sine / b.width;
  return onA > kInside && onA < 1.0f - kInside && onB > kInside && onB < 1.0f - kInside;
}

}  // namespace

CourseTrees findCrossedCards(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> triangles, std::span<const std::uint32_t> pictureOfTriangle) {
  CourseTrees result;
  const std::size_t count = triangles.size() / 3;
  result.treeOfTriangle.assign(count, CourseTrees::kNone);
  // The flat pieces: the triangles of a picture joined over the edges they share (by position) where they lie on one plane.
  std::vector<std::uint32_t> piece(count);
  std::iota(piece.begin(), piece.end(), 0u);
  std::vector<std::array<float, 3>> normal(count);
  std::vector<bool> usable(count, false);
  std::map<std::tuple<std::uint32_t, std::array<float, 3>, std::array<float, 3>>, std::vector<std::uint32_t>> edges;
  for (std::uint32_t t = 0; t < count; ++t) {
    if (pictureOfTriangle[t] == CourseTrees::kNone) continue;
    const std::array<float, 3>* p[3];
    for (std::size_t k = 0; k < 3; ++k) p[k] = &positions[triangles[t * 3 + k]];
    float u[3], v[3];
    for (std::size_t k = 0; k < 3; ++k) u[k] = (*p[1])[k] - (*p[0])[k], v[k] = (*p[2])[k] - (*p[0])[k];
    const std::array<float, 3> n = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    const float length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (!(length > 1e-3f)) continue;
    usable[t] = true;
    normal[t] = {n[0] / length, n[1] / length, n[2] / length};
    for (std::size_t k = 0; k < 3; ++k) {
      const std::array<float, 3>&a = *p[k], &b = *p[(k + 1) % 3];
      std::vector<std::uint32_t>& others = edges[{pictureOfTriangle[t], std::min(a, b), std::max(a, b)}];
      for (const std::uint32_t o : others) {
        if (std::fabs(normal[t][0] * normal[o][0] + normal[t][1] * normal[o][1] + normal[t][2] * normal[o][2]) >= kFlatCosine) join(piece, t, o);
      }
      others.push_back(t);
    }
  }
  std::vector<Card> cards;
  std::vector<std::uint32_t> cardOf(count, CourseTrees::kNone), members;
  {
    std::vector<std::uint32_t> order;
    for (std::uint32_t t = 0; t < count; ++t) {
      if (usable[t]) piece[t] = rootOf(piece, t), order.push_back(t);
    }
    std::stable_sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return piece[a] < piece[b]; });
    for (std::size_t at = 0; at < order.size();) {
      const std::uint32_t root = piece[order[at]];
      members.clear();
      while (at < order.size() && piece[order[at]] == root) members.push_back(order[at++]);
      Card card;
      card.picture = pictureOfTriangle[root];
      const std::array<float, 3>& n = normal[root];
      const float level = std::hypot(n[0], n[2]);
      card.along[0] = level > 1e-6f ? -n[2] / level : 1.0f;
      card.along[1] = level > 1e-6f ? n[0] / level : 0.0f;
      float least = 0.0f, most = 0.0f, low[3], high[3];
      bool first = true;
      for (const std::uint32_t t : members) {
        cardOf[t] = static_cast<std::uint32_t>(cards.size());
        for (std::size_t k = 0; k < 3; ++k) {
          const std::array<float, 3>& p = positions[triangles[t * 3 + k]];
          const float s = p[0] * card.along[0] + p[2] * card.along[1];
          least = first ? s : std::min(least, s), most = first ? s : std::max(most, s);
          for (std::size_t c = 0; c < 3; ++c) low[c] = first ? p[c] : std::min(low[c], p[c]), high[c] = first ? p[c] : std::max(high[c], p[c]);
          first = false;
        }
      }
      for (std::size_t c = 0; c < 3; ++c) card.mid[c] = (low[c] + high[c]) * 0.5f;
      card.top = low[1], card.bottom = high[1], card.width = most - least;
      const float middle = card.mid[0] * card.along[0] + card.mid[2] * card.along[1];
      card.from[0] = card.mid[0] + card.along[0] * (least - middle), card.from[1] = card.mid[2] + card.along[1] * (least - middle);
      card.upright = std::fabs(n[1]) <= kUprightSine && card.width > 1.0f && card.width <= kWidestOfHeight * (card.bottom - card.top);
      cards.push_back(card);
    }
  }
  // The cards that cross, by picture and then along x.
  std::vector<std::uint32_t> order(cards.size()), tree(cards.size());
  std::iota(order.begin(), order.end(), 0u);
  std::iota(tree.begin(), tree.end(), 0u);
  std::sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return std::tie(cards[a].picture, cards[a].mid[0], a) < std::tie(cards[b].picture, cards[b].mid[0], b); });
  std::vector<bool> crossed(cards.size(), false);
  for (std::size_t i = 0; i < order.size(); ++i) {
    const Card& a = cards[order[i]];
    if (!a.upright) continue;
    for (std::size_t j = i + 1; j < order.size(); ++j) {
      const Card& b = cards[order[j]];
      if (b.picture != a.picture || b.mid[0] - a.mid[0] > a.width * (0.5f + 0.5f * kMostUnequalWidth)) break;
      if (!b.upright || !cross(a, b)) continue;
      crossed[order[i]] = crossed[order[j]] = true;
      join(tree, order[i], order[j]);
    }
  }
  struct Bounds {
    float low[3], high[3];
    std::uint32_t picture;
  };
  std::vector<Bounds> bounds;
  std::vector<std::uint32_t> treeOfCard(cards.size(), CourseTrees::kNone), numberOf(cards.size(), CourseTrees::kNone);
  for (std::uint32_t c = 0; c < cards.size(); ++c) {
    if (!crossed[c]) continue;
    const std::uint32_t root = rootOf(tree, c);
    const Card& card = cards[c];
    const float ends[2][3] = {{card.from[0], card.top, card.from[1]}, {card.from[0] + card.along[0] * card.width, card.bottom, card.from[1] + card.along[1] * card.width}};
    if (numberOf[root] == CourseTrees::kNone) {
      numberOf[root] = static_cast<std::uint32_t>(bounds.size());
      bounds.push_back({{ends[0][0], ends[0][1], ends[0][2]}, {ends[0][0], ends[0][1], ends[0][2]}, card.picture});
    }
    treeOfCard[c] = numberOf[root];
    Bounds& b = bounds[numberOf[root]];
    for (const auto& end : ends) {
      for (std::size_t k = 0; k < 3; ++k) b.low[k] = std::min(b.low[k], end[k]), b.high[k] = std::max(b.high[k], end[k]);
    }
  }
  for (std::uint32_t t = 0; t < bounds.size(); ++t) {   // the picture's other pieces inside a tree
    const Bounds& b = bounds[t];
    const auto begin = std::lower_bound(order.begin(), order.end(), std::pair{b.picture, b.low[0]}, [&](std::uint32_t c, const std::pair<std::uint32_t, float>& v) { return std::pair{cards[c].picture, cards[c].mid[0]} < v; });
    for (auto at = begin; at != order.end() && cards[*at].picture == b.picture && cards[*at].mid[0] <= b.high[0]; ++at) {
      const Card& card = cards[*at];
      if (treeOfCard[*at] != CourseTrees::kNone || card.width > 2.0f * std::max(b.high[0] - b.low[0], b.high[2] - b.low[2])) continue;
      const float off = std::hypot(card.mid[0] - (b.low[0] + b.high[0]) * 0.5f, card.mid[2] - (b.low[2] + b.high[2]) * 0.5f);
      if (card.mid[1] >= b.low[1] && card.mid[1] <= b.high[1] && off <= 0.25f * std::max(b.high[0] - b.low[0], b.high[2] - b.low[2])) treeOfCard[*at] = t;   // (well inside: a fence that ends at the tree is no part of it)
    }
  }
  for (const Bounds& b : bounds) {
    TreeBody body;
    for (std::size_t k = 0; k < 3; ++k) body.centre[k] = (b.low[k] + b.high[k]) * 0.5f;
    result.trees.push_back(body);
  }
  for (std::uint32_t t = 0; t < count; ++t) {
    if (cardOf[t] == CourseTrees::kNone || treeOfCard[cardOf[t]] == CourseTrees::kNone) continue;
    result.treeOfTriangle[t] = treeOfCard[cardOf[t]];
    TreeBody& body = result.trees[result.treeOfTriangle[t]];
    for (std::size_t k = 0; k < 3; ++k) {
      const std::array<float, 3>& p = positions[triangles[t * 3 + k]];
      body.reach = std::max(body.reach, std::hypot(p[0] - body.centre[0], p[2] - body.centre[2]));
    }
  }
  return result;
}

bool showsCutOut(const Scene& scene, const Material& material) {
  if (material.texture == kNoTexture || material.billboard || !material.state.output.alphaTest.enabled) return false;
  const auto index = static_cast<std::size_t>(material.texture);
  if (index >= scene.textures.size() || scene.textures[index].levels.empty()) return false;
  const SceneTexture& texture = scene.textures[index];
  const SceneTextureLevel& level = texture.levels[0];
  if (level.width == 0 || level.height == 0 || !holdsLevel(texture.storage, level)) return false;
  const std::uint32_t stepX = std::max(level.width / 64u, 1u), stepY = std::max(level.height / 64u, 1u);
  std::size_t clear = 0, all = 0;
  for (std::uint32_t y = 0; y < level.height; y += stepY) {
    for (std::uint32_t x = 0; x < level.width; x += stepX) {
      ++all;
      if (texelAlpha(texture.storage, level, std::size_t{y} * level.width + x) < 32) ++clear;
    }
  }
  return static_cast<float>(clear) >= kLeastClearShare * static_cast<float>(all);
}

TreeVertexLight treeVertexLight(const TreeBody& tree, const std::array<float, 3>& at, std::span<const std::array<float, 3>> corners) {
  const float reach = std::max(tree.reach, 1e-3f);
  const float x = (at[0] - tree.centre[0]) / reach * kTreeOut, z = (at[2] - tree.centre[2]) / reach * kTreeOut;
  const float length = std::sqrt(x * x + z * z + kTreeUp * kTreeUp);
  TreeVertexLight light;
  light.normal = {x / length, -kTreeUp / length, z / length};
  for (const std::array<float, 3>& c : corners) {
    light.clear = std::max(light.clear, (c[0] - at[0]) * light.normal[0] + (c[1] - at[1]) * light.normal[1] + (c[2] - at[2]) * light.normal[2]);
  }
  light.clear += kClearOfTree;
  return light;
}

}  // namespace kamata::render
