// pops.py's eyes: draws a course's sections from the road, each pixel with its block, and settles the sections' lists. In: the file that pops.py writes. Out: the lists, as seen.txt has them.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace {

constexpr int kWidth = 480, kHeight = 270, kSection = 20;
constexpr float kNear = 8.0f, kMetre = 16.0f, kEyeHeight = 40.0f;
constexpr float kShows = 8.0f;             // pixels, less what the fog takes: what comes or goes and is smaller is not noticed
constexpr float kGrows = 1.6f;             // drawn from farther back, a block may show this much larger than where RR2 brings it, no more
constexpr int kFarthestBack = 15;          // sections
constexpr std::size_t kMostSeen = 254;     // a list holds 255 blocks
constexpr int kNothing = -1;
constexpr float kTurns[] = {0.0f, -0.6f, 0.6f};   // where the camera looks, off the road's way: a car in a drift shows its sides
constexpr float kBehind = 1.2f;            // what is seen in a block's place is this much farther, or the block stands for a likeness of itself

struct Triangle { float p[9], t[6], block, picture, flags; };
struct Alpha { int width = 0, height = 0; std::vector<unsigned char> texels; };
struct Eye { std::array<float, 3> at, ahead, right, up; };
struct Picture { std::vector<float> near; std::vector<int> block; };   // one over the depth, and the block; kNothing: the sky
struct FogKey { float node, start, end; };

int nodes, blocks;
std::vector<float> road, share;            // share: nodes x blocks, how much of the block RR2 draws from the node
std::vector<Triangle> triangles;
std::vector<Alpha> alphas;
std::vector<std::vector<int>> lists, byBlock;
std::vector<FogKey> fog;

template <class T> void take(std::FILE* f, T* to, std::size_t count) {
  if (std::fread(to, sizeof(T), count, f) != count) { std::fputs("pops: the scene's file is cut short\n", stderr); std::exit(1); }
}

void load(const char* path) {
  std::FILE* f = std::fopen(path, "rb");
  if (f == nullptr) { std::perror(path); std::exit(1); }
  int head[6];
  take(f, head, 6);
  nodes = head[0]; blocks = head[4];
  road.resize(std::size_t(nodes) * 3); take(f, road.data(), road.size());
  triangles.resize(head[1]); take(f, triangles.data(), triangles.size());
  alphas.resize(head[2]);
  for (Alpha& a : alphas) {
    int size[2];
    take(f, size, 2);
    a.width = size[0]; a.height = size[1];
    a.texels.resize(std::size_t(a.width) * a.height); take(f, a.texels.data(), a.texels.size());
  }
  lists.resize(head[3]);
  for (auto& list : lists) { int n; take(f, &n, 1); list.resize(n); take(f, list.data(), list.size()); }
  fog.resize(head[5]); take(f, fog.data(), fog.size());
  share.resize(std::size_t(nodes) * blocks); take(f, share.data(), share.size());
  std::fclose(f);
  byBlock.resize(blocks);
  for (std::size_t i = 0; i < triangles.size(); ++i) byBlock[int(triangles[i].block)].push_back(int(i));
}

// The camera behind a car at the node, which drives towards the lower ones (y down).
Eye eyeAt(int node, float turn = 0) {
  const auto point = [](int k) { return &road[3 * std::size_t((k % nodes + nodes) % nodes)]; };
  const float *a = point(node + 5), *b = point(node - 6);
  const float dx = b[0] - a[0], dz = b[2] - a[2], slope = (b[1] - a[1]) / std::hypot(dx, dz), way = std::atan2(dx, dz) + turn, level = 1 / std::sqrt(1 + slope * slope);
  Eye e;
  e.at = {a[0], a[1] - kEyeHeight, a[2]};
  e.ahead = {std::sin(way) * level, slope * level, std::cos(way) * level};
  e.right = {-std::cos(way), 0, std::sin(way)};
  e.up = {e.ahead[1] * e.right[2] - e.ahead[2] * e.right[1], e.ahead[2] * e.right[0] - e.ahead[0] * e.right[2], e.ahead[0] * e.right[1] - e.ahead[1] * e.right[0]};
  if (e.up[1] < 0) for (float& v : e.up) v = -v;
  return e;
}

float dot(const std::array<float, 3>& a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

void draw(const Eye& eye, const std::vector<char>& on, Picture& out) {
  static const float focal = kWidth / 2 / std::tan(0.55f);
  struct Corner { float x, y, z, u, v; };
  out.near.assign(kWidth * kHeight, 0);
  out.block.assign(kWidth * kHeight, kNothing);
  for (int block = 0; block < blocks; ++block) {
    if (!on[block]) continue;
    for (const int index : byBlock[block]) {
      const Triangle& t = triangles[index];
      const int flags = int(t.flags);
      if (flags & 1) continue;   // blended
      Corner in[3], cut[4];
      int count = 0;
      for (int i = 0; i < 3; ++i) {
        const float d[3] = {t.p[3 * i] - eye.at[0], t.p[3 * i + 1] - eye.at[1], t.p[3 * i + 2] - eye.at[2]};
        in[i] = {dot(eye.right, d), dot(eye.up, d), dot(eye.ahead, d), t.t[2 * i], t.t[2 * i + 1]};
      }
      for (int i = 0; i < 3; ++i) {
        const Corner &a = in[i], &b = in[(i + 1) % 3];
        if (a.z >= kNear) cut[count++] = a;
        if ((a.z >= kNear) == (b.z >= kNear)) continue;
        const float s = (kNear - a.z) / (b.z - a.z);
        cut[count++] = {a.x + s * (b.x - a.x), a.y + s * (b.y - a.y), kNear, a.u + s * (b.u - a.u), a.v + s * (b.v - a.v)};
      }
      for (int k = 1; k + 1 < count; ++k) {
        const Corner* c[3] = {cut, cut + k, cut + k + 1};
        float x[3], y[3], w[3];
        for (int i = 0; i < 3; ++i) { w[i] = 1 / c[i]->z; x[i] = kWidth / 2 + focal * c[i]->x * w[i]; y[i] = kHeight / 2 + focal * c[i]->y * w[i]; }
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (std::fabs(area) < 1e-6f) continue;
        const int x0 = int(std::max(0.0f, std::floor(std::min({x[0], x[1], x[2]})))), x1 = int(std::min(kWidth - 1.0f, std::ceil(std::max({x[0], x[1], x[2]}))));
        const int y0 = int(std::max(0.0f, std::floor(std::min({y[0], y[1], y[2]})))), y1 = int(std::min(kHeight - 1.0f, std::ceil(std::max({y[0], y[1], y[2]}))));
        for (int py = y0; py <= y1; ++py) {
          for (int px = x0; px <= x1; ++px) {
            const float fx = px + 0.5f, fy = py + 0.5f;
            const float b1 = ((fx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (fy - y[0])) / area, b2 = ((x[1] - x[0]) * (fy - y[0]) - (fx - x[0]) * (y[1] - y[0])) / area, b0 = 1 - b1 - b2;
            if (b0 < 0 || b1 < 0 || b2 < 0) continue;
            const float near = b0 * w[0] + b1 * w[1] + b2 * w[2];
            const int at = py * kWidth + px;
            if (near <= out.near[at]) continue;
            if ((flags & 2) && t.picture >= 0) {   // cut out: a tree's card
              const Alpha& a = alphas[std::size_t(t.picture)];
              const auto wrapped = [](float v, bool clamp) { return clamp ? std::clamp(v, 0.0f, 0.9999f) : v - std::floor(v); };
              const float u = wrapped((b0 * w[0] * c[0]->u + b1 * w[1] * c[1]->u + b2 * w[2] * c[2]->u) / near, flags & 4);
              const float v = wrapped((b0 * w[0] * c[0]->v + b1 * w[1] * c[1]->v + b2 * w[2] * c[2]->v) / near, flags & 8);
              if (a.texels[std::size_t(std::min(int(v * a.height), a.height - 1)) * a.width + std::min(int(u * a.width), a.width - 1)] < 100) continue;
            }
            out.near[at] = near;
            out.block[at] = block;
          }
        }
      }
    }
  }
}

// How much of a pixel the fog leaves.
struct Clear {
  float start = 0, end = 1;
  explicit Clear(int node) {
    for (const FogKey& key : fog) {
      start = key.start * kMetre; end = key.end * kMetre;
      if (key.node <= node) break;
    }
  }
  float of(float near) const { return std::clamp((end - 1 / near) / (end - start), 0.0f, 1.0f); }
};

int nodeOf(int section, int place) { return std::min(nodes - 1, kSection * section + place); }
int around(int section) { const int n = int(lists.size()); return (section % n + n) % n; }
bool has(const std::vector<int>& list, int block) { return std::find(list.begin(), list.end(), block) != list.end(); }

std::vector<char> shown(const std::vector<int>& list) {
  std::vector<char> on(blocks, 0);
  for (const int b : list) on[b] = 1;
  return on;
}

void eachSection(const std::function<void(int)>& work) {
  std::atomic<int> next{0};
  std::vector<std::thread> threads;
  for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency()); ++i)
    threads.emplace_back([&] { for (int s = next++; s < int(lists.size()); s = next++) work(s); });
  for (auto& t : threads) t.join();
}

// Takes out what the list has only for another part of the section, and which shows badly where RR2 does not draw it.
int takeOut() {
  const auto before = lists;
  std::atomic<int> taken{0};
  eachSection([&](int section) {
    struct Sum { float without = 0, with = 0, nearest = 1e9f; int hangs = 0; };
    std::map<int, Sum> sums;
    const auto on = shown(before[section]);
    Picture picture;
    for (const int place : {19, 16, 13, 10, 7, 4, 1}) {
      const int node = nodeOf(section, place);
      const float* drawn = &share[std::size_t(node) * blocks];
      const Clear clear(node);
      draw(eyeAt(node), on, picture);
      for (int x = 0; x < kWidth; ++x) {
        int above = kNothing;
        for (int y = 0; y < kHeight; ++y) {
          const int at = y * kWidth + x, block = picture.block[at];
          if (block == kNothing && above != kNothing && drawn[above] < 0.5f) ++sums[above].hangs;
          if (block != kNothing) {
            Sum& sum = sums[block];
            (drawn[block] < 0.5f ? sum.without : sum.with) += clear.of(picture.near[at]);
            sum.nearest = std::min(sum.nearest, 1 / picture.near[at] / kMetre);
          }
          above = block;
        }
      }
    }
    for (const auto& [block, sum] : sums) {
      const bool hangs = sum.hangs > 12 && sum.with < sum.without * 0.5f;
      const bool strays = sum.hangs <= 12 && sum.with < sum.without * 0.2f && sum.nearest > 120 && !has(before[around(section - 1)], block);   // and is gone at the next section
      if (sum.without <= 40 || (!hangs && !strays)) continue;
      std::erase(lists[section], block);
      ++taken;
    }
  });
  return taken;
}

// How a block shows from three places of a section, drawn with the section's list.
struct Look { float most = 0; int pixels = 0, hangs = 0, more = 0; };   // more: the scenery with sky right under it, over what there is without the block

Look lookAt(int section, int block, float turn, std::vector<char> on) {
  Look look;
  Picture picture;
  const auto overSky = [&] {
    int n = 0;
    for (int at = kWidth; at < kWidth * kHeight; ++at) n += picture.block[at] == kNothing && picture.block[at - kWidth] != kNothing;
    return n;
  };
  for (const int place : {19, 10, 0}) {
    const int node = nodeOf(section, place);
    const Eye eye = eyeAt(node, turn);
    const Clear clear(node);
    on[block] = 1;
    draw(eye, on, picture);
    float shows = 0;
    int pixels = 0;
    for (int at = 0; at < kWidth * kHeight; ++at) {
      if (picture.block[at] != block) continue;
      ++pixels;
      shows += clear.of(picture.near[at]);
      look.hangs += at + kWidth < kWidth * kHeight && picture.block[at + kWidth] == kNothing;
    }
    look.most = std::max(look.most, shows);
    look.pixels += pixels;
    if (pixels == 0) continue;
    look.more += overSky();
    on[block] = 0;
    draw(eye, on, picture);
    look.more -= overSky();
  }
  return look;
}

// What comes up against the sky at a section's start is drawn in the sections before it (`back` 1), and what goes in those after it (-1), for as long as it shows.
int drawLonger(int back) {
  const auto before = lists;
  std::vector<std::pair<int, int>> more;
  std::mutex guard;
  eachSection([&](int section) {
    const int last = around(section + 1), from = back > 0 ? last : section, to = back > 0 ? section : last;
    const int node = nodeOf(section, kSection - 1);
    const Clear clear(node);
    const auto there = shown(before[from]), then = shown(before[to]);
    Picture without, with;
    for (const float turn : kTurns) {
      const Eye eye = eyeAt(node, turn);
      draw(eye, there, without);
      draw(eye, then, with);
      std::map<int, std::pair<float, float>> changes;   // the block's pixels, and those of them against the sky or what stands well behind
      for (int at = 0; at < kWidth * kHeight; ++at) {
        const int block = with.block[at];
        if (block == kNothing || there[block]) continue;
        const float shows = clear.of(with.near[at]);
        changes[block].first += shows;
        if (without.block[at] == kNothing || with.near[at] > without.near[at] * kBehind) changes[block].second += shows;
      }
      for (const auto& [block, change] : changes) {
        if (change.second < kShows || change.second <= change.first * 0.5f) continue;   // else it stands for something else that goes: a building for its far likeness
        int place = from;
        for (int step = 0; step < kFarthestBack && !has(before[place], block) && before[place].size() < kMostSeen; ++step, place = around(place + back)) {
          const Look look = lookAt(place, block, turn, shown(before[place]));
          if (look.most < kShows) break;
          if (look.hangs > std::max(6, look.pixels / 12) && look.more > 4) break;
          if (look.most > kGrows * change.first + 20 && look.more > -8) break;
          const std::lock_guard<std::mutex> lock(guard);
          more.emplace_back(place, block);
        }
      }
    }
  });
  std::sort(more.begin(), more.end());
  int added = 0;
  for (const auto& [section, block] : more) {
    if (has(lists[section], block) || lists[section].size() >= kMostSeen) continue;
    lists[section].push_back(block);
    ++added;
  }
  return added;
}

}  // namespace

int main(int count, char** words) {
  if (count != 2) { std::fputs("usage: pops <the file that pops.py writes>\n", stderr); return 1; }
  load(words[1]);
  const auto changed = [] {   // the pixels that come or go at the sections' starts, over the three ways to look
    std::vector<float> most(lists.size(), 0);
    eachSection([&](int section) {
      const int node = nodeOf(section, kSection - 1);
      const Clear clear(node);
      Picture a, b;
      for (const float turn : kTurns) {
        draw(eyeAt(node, turn), shown(lists[section]), a);
        draw(eyeAt(node, turn), shown(lists[around(section + 1)]), b);
        float n = 0;
        for (int at = 0; at < kWidth * kHeight; ++at) {
          const float low = std::min(a.near[at], b.near[at]), high = std::max(a.near[at], b.near[at]);
          if (high > low * kBehind) n += clear.of(high);
        }
        most[section] = std::max(most[section], n);
      }
    });
    int places = 0;
    float sum = 0;
    for (const float n : most) { places += n > 100; sum += n; }
    return std::pair(places, sum);
  };
  const auto [placesBefore, sumBefore] = changed();
  const int taken = takeOut();
  int added = 0;
  for (const int back : {1, 1, -1, -1}) added += drawLonger(back);
  for (std::size_t s = 0; s < lists.size(); ++s) {
    std::printf("seen %zu", s);
    for (const int block : lists[s]) std::printf(" %d", block);
    std::puts("");
  }
  const auto [places, sum] = changed();
  std::fprintf(stderr, "%d taken out, %d drawn longer; scenery comes or goes in %d places of %zu (%d before), %.0f pixels (%.0f before)\n", taken, added, places, lists.size(), placesBefore, sum, sumBefore);
}
