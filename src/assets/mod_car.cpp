#include <algorithm>
#include "assets/mod_car.h"
#include "assets/mod_engine_model.h"
#include "assets/sound/song_file.h"

#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <iterator>
#include <map>
#include <optional>
#include <utility>

namespace kamata::assets {
namespace {

std::vector<ModCarPack> g_cars;
std::vector<ModEngineSound> g_engineSounds;
std::vector<ModTrack> g_tracks;
std::int32_t g_test = -1;
std::int32_t g_chosen = -1;

class Reader {
 public:
  explicit Reader(const std::vector<std::uint8_t>& b) : b_(b) {}
  template <class T> T get() {
    T v{};
    if (at_ + sizeof(T) > b_.size()) { ok_ = false; return v; }
    std::memcpy(&v, b_.data() + at_, sizeof(T));
    at_ += sizeof(T);
    return v;
  }
  bool ok() const { return ok_; }
  bool left(std::size_t n) const { return at_ + n <= b_.size(); }
 private:
  const std::vector<std::uint8_t>& b_;
  std::size_t at_ = 0;
  bool ok_ = true;
};

// ---- The brake discs' glow: RRV draws, just outside the disc of each of its wheels, a square of block type 15 (`kModBrakeGlowKind`), whose alpha is the car's ramp word: it rises while the car
// brakes hard at speed and falls slowly after (sim/player_flags.h, sim/lamp_table.h). RR2's wheels have the disc and no such square: it is made here, from the disc the pack holds.
constexpr std::uint16_t kNearWheels = 4, kGlowingWheels = 12;   // the wheel set's parts: four a level of detail; RRV's glow at the first three levels
constexpr float kLeastDisc = 2.1f, kGreatestDisc = 3.3f;         // a brake disc's radius (1/16 m): a wheel's back plate and its tyre are wider, the hub's cap narrower
constexpr float kFlat = 0.03f, kGlowGap = 0.05f;                 // the glow's plane lies this far outside the disc's, short of the calliper's

struct BrakeDisc { std::size_t range = 0; float x = 0.0f, radius = 0.0f; };

// The range of a wheel that is its brake disc: flat across the axle, centred on it and of a disc's size, either a square with the disc in its picture (RR2's) or a round mesh.
std::optional<BrakeDisc> brakeDiscOf(const ModCarPart& wheel) {
  for (std::size_t i = 0; i < wheel.ranges.size(); ++i) {
    const ModCarPart::Range& range = wheel.ranges[i];
    if (range.count < 6 || range.texture < 0) continue;
    float least[3] = {1e30f, 1e30f, 1e30f}, most[3] = {-1e30f, -1e30f, -1e30f}, nearest = 1e30f, farthest = 0.0f;
    for (std::uint32_t k = 0; k < range.count; ++k) {
      const geometry::CarVertex& v = wheel.vertices[wheel.indices[range.first + k]];
      for (int a = 0; a < 3; ++a) { least[a] = std::min(least[a], v.position[a]); most[a] = std::max(most[a], v.position[a]); }
      const float reach = std::hypot(v.position[1], v.position[2]);
      nearest = std::min(nearest, reach);
      farthest = std::max(farthest, reach);
    }
    if (most[0] - least[0] > kFlat) continue;
    const bool square = range.count == 6 && nearest > 0.98f * farthest;   // (it may be turned about the axle: its corners' reach says its size)
    const bool centred = square || (std::fabs(least[1] + most[1]) < 0.1f * farthest && std::fabs(least[2] + most[2]) < 0.1f * farthest);
    const float radius = square ? farthest / std::sqrt(2.0f) : farthest;
    if (centred && radius >= kLeastDisc && radius <= kGreatestDisc) return BrakeDisc{i, (least[0] + most[0]) * 0.5f, radius};
  }
  return std::nullopt;
}

// RRV's picture of the glow (one colour, a ring from 0.64 to 0.96 of the disc's radius), drawn finer and with soft edges.
ModCarPicture brakeGlowPicture() {
  constexpr std::uint32_t kSize = 128, kColour = 0x0031CDu;   // (205, 49, 0), red in the low byte
  constexpr float kInner = 0.64f, kOuter = 0.96f, kSoft = 0.05f;
  ModCarPicture picture;
  picture.width = picture.height = kSize;
  picture.rgba.reserve(std::size_t{kSize} * kSize);
  for (std::uint32_t y = 0; y < kSize; ++y) {
    for (std::uint32_t x = 0; x < kSize; ++x) {
      const float half = kSize * 0.5f, reach = std::hypot((static_cast<float>(x) + 0.5f) / half - 1.0f, (static_cast<float>(y) + 0.5f) / half - 1.0f);
      const float strength = std::clamp(std::min(reach - kInner, kOuter - reach) / kSoft + 0.5f, 0.0f, 1.0f);
      picture.rgba.push_back(kColour | static_cast<std::uint32_t>(std::lround(strength * 255.0f)) << 24);
    }
  }
  return picture;
}

void addBrakeGlow(ModCarPack& pack) {
  std::array<std::optional<BrakeDisc>, kNearWheels> near;   // by wheel: a far wheel made without its disc takes the near one's place and size
  const std::int32_t picture = static_cast<std::int32_t>(pack.pictures.size());
  bool any = false;
  for (std::uint16_t index = 0; index < kGlowingWheels; ++index) {
    const auto wheel = std::find_if(pack.parts.begin(), pack.parts.end(), [&](const ModCarPart& p) { return p.wheelSet && p.index == index; });
    if (wheel == pack.parts.end() || wheel->ranges.empty()) continue;
    std::optional<BrakeDisc> disc = brakeDiscOf(*wheel);
    if (index < kNearWheels) near[index] = disc;
    const bool own = disc.has_value();
    if (!own) disc = near[index % kNearWheels];
    if (!disc) continue;
    const float side = disc->x < 0.0f ? -1.0f : 1.0f;   // outwards
    const std::uint32_t firstVertex = static_cast<std::uint32_t>(wheel->vertices.size()), firstIndex = static_cast<std::uint32_t>(wheel->indices.size());
    for (const auto& [y, z] : {std::pair{-1.0f, -1.0f}, std::pair{-1.0f, 1.0f}, std::pair{1.0f, 1.0f}, std::pair{1.0f, -1.0f}})
      wheel->vertices.push_back({{disc->x + side * kGlowGap, y * disc->radius, z * disc->radius}, {side, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {(z + 1.0f) * 0.5f, (y + 1.0f) * 0.5f}});
    for (const std::uint32_t corner : {0u, 1u, 2u, 0u, 2u, 3u}) wheel->indices.push_back(firstVertex + corner);
    // Drawn right after the disc: the spokes, drawn later and blended at their edges, stay over it.
    const std::size_t place = own ? disc->range + 1 : wheel->ranges.size();
    wheel->ranges.insert(wheel->ranges.begin() + static_cast<std::ptrdiff_t>(place), {firstIndex, 6, picture, kModBrakeGlowKind});
    any = true;
  }
  if (any) pack.pictures.push_back(brakeGlowPicture());
}

}  // namespace

std::map<std::size_t, ModCarPicture> readCleanBody(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) return {};
  const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const auto damaged = [&] {
    std::fprintf(stderr, "%s is damaged: the car's own prints are cleared instead\n", file.string().c_str());
    return std::map<std::size_t, ModCarPicture>{};
  };
  if (bytes.size() < 8 || std::memcmp(bytes.data(), "KMB1", 4) != 0) return damaged();
  Reader r(bytes);
  (void)r.get<std::uint32_t>();
  const std::uint32_t pictures = r.get<std::uint32_t>();
  std::map<std::size_t, ModCarPicture> out;
  for (std::uint32_t i = 0; i < pictures; ++i) {
    if (!r.left(12)) return damaged();
    const std::uint32_t place = r.get<std::uint32_t>();
    ModCarPicture p;
    p.width = r.get<std::uint32_t>();
    p.height = r.get<std::uint32_t>();
    const std::size_t n = std::size_t{p.width} * p.height;
    if (p.width == 0 || p.height == 0 || p.width > 4096 || p.height > 4096 || !r.left(n * 4 + (n + 3) / 4 * 4)) return damaged();
    p.rgba.resize(n);
    for (auto& texel : p.rgba) texel = r.get<std::uint32_t>();
    p.paintMask.resize((n + 3) / 4 * 4);
    for (auto& paint : p.paintMask) paint = r.get<std::uint8_t>();
    p.paintMask.resize(n);
    out.insert_or_assign(place, std::move(p));
  }
  return out;
}

core::Outcome<ModCarPack> readModCarPack(const std::filesystem::path& file) {
  using Result = core::Outcome<ModCarPack>;
  std::ifstream in(file, std::ios::binary);
  if (!in) return Result::failure("cannot open " + file.string());
  const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  Reader r(bytes);
  const bool seven = bytes.size() >= 4 && std::memcmp(bytes.data(), "KMC7", 4) == 0;
  if (bytes.size() < 4 || (!seven && std::memcmp(bytes.data(), "KMC6", 4) != 0)) return Result::failure(file.string() + " is not a car pack of this version (KMC6 or KMC7): convert it again");
  (void)r.get<std::uint32_t>();
  ModCarPack pack;
  pack.folder = file.parent_path();
  pack.name = file.parent_path().filename().string();
  pack.baseModel = static_cast<std::int32_t>(r.get<std::uint32_t>());
  for (auto& anchor : pack.anchors) for (float& c : anchor) c = r.get<float>();
  pack.sideFirst = r.get<float>();
  pack.sideSecond = r.get<float>();
  pack.reachRear = r.get<float>();
  pack.reachFront = r.get<float>();
  const std::uint32_t hinges = r.get<std::uint32_t>();   // KMC6: the extra pieces' hinges (the pop-up lamps)
  if (hinges > 2) return Result::failure(file.string() + ": " + std::to_string(hinges) + " hinges");
  for (std::uint32_t i = 0; i < hinges && r.ok(); ++i) {
    ModCarPack::Hinge h;
    h.piece = r.get<std::uint32_t>();
    for (float& c : h.point) c = r.get<float>();
    h.scale = r.get<float>();
    if (seven) h.fixedTurn = r.get<float>();   // KMC7: the hinge's fixed turn about y, after the lamp's about x (the game's extra piece frame)
    if (h.piece < 2) pack.hinges.push_back(h);
  }
  const std::uint32_t pictures = r.get<std::uint32_t>();
  if (pictures > 256) return Result::failure(file.string() + ": " + std::to_string(pictures) + " pictures");
  for (std::uint32_t i = 0; i < pictures && r.ok(); ++i) {
    ModCarPicture p;
    p.width = r.get<std::uint32_t>();
    p.height = r.get<std::uint32_t>();
    const std::uint32_t flags = r.get<std::uint32_t>();   // bit 0: a paint mask follows the texels (a byte a texel, the run padded to 4 bytes)
    if (p.width == 0 || p.height == 0 || p.width > 4096 || p.height > 4096 || !r.left(std::size_t{p.width} * p.height * 4)) return Result::failure(file.string() + ": picture " + std::to_string(i) + " is damaged");
    p.rgba.resize(std::size_t{p.width} * p.height);
    for (auto& texel : p.rgba) texel = r.get<std::uint32_t>();
    if ((flags & 1u) != 0) {
      const std::size_t n = std::size_t{p.width} * p.height;
      if (!r.left((n + 3) / 4 * 4)) return Result::failure(file.string() + ": picture " + std::to_string(i) + "'s paint mask is damaged");
      p.paintMask.resize(n);
      for (std::size_t k = 0; k < (n + 3) / 4; ++k) {
        const std::uint32_t w = r.get<std::uint32_t>();
        for (std::size_t b = 0; b < 4 && k * 4 + b < n; ++b) p.paintMask[k * 4 + b] = static_cast<std::uint8_t>(w >> (8 * b));
      }
    }
    pack.pictures.push_back(std::move(p));
  }
  const std::uint32_t parts = r.get<std::uint32_t>();
  if (parts > 256) return Result::failure(file.string() + ": " + std::to_string(parts) + " parts");
  for (std::uint32_t i = 0; i < parts && r.ok(); ++i) {
    ModCarPart part;
    part.wheelSet = r.get<std::uint8_t>() != 0;
    part.kind = r.get<std::uint8_t>();
    part.index = r.get<std::uint16_t>();
    const std::uint32_t vertices = r.get<std::uint32_t>(), indices = r.get<std::uint32_t>(), ranges = r.get<std::uint32_t>();
    if (!r.left(std::size_t{vertices} * 32 + std::size_t{indices} * 4 + std::size_t{ranges} * 16) || indices % 3 != 0) return Result::failure(file.string() + ": part " + std::to_string(i) + " is damaged");
    for (std::uint32_t v = 0; v < vertices; ++v) {
      geometry::CarVertex x{};
      for (float& c : x.position) c = r.get<float>();
      for (float& c : x.normal) c = r.get<float>();
      for (float& c : x.uv) c = r.get<float>();
      for (float& c : x.colour) c = 1.0f;
      part.vertices.push_back(x);
    }
    for (std::uint32_t k = 0; k < indices; ++k) {
      const std::uint32_t index = r.get<std::uint32_t>();
      if (index >= vertices) return Result::failure(file.string() + ": part " + std::to_string(i) + " names vertex " + std::to_string(index) + " of " + std::to_string(vertices));
      part.indices.push_back(index);
    }
    for (std::uint32_t k = 0; k < ranges; ++k) {
      ModCarPart::Range range;
      range.first = r.get<std::uint32_t>();
      range.count = r.get<std::uint32_t>();
      range.texture = r.get<std::int32_t>();
      range.kind = r.get<std::uint32_t>();
      if (range.kind > 8) return Result::failure(file.string() + ": part " + std::to_string(i) + " has a range of kind " + std::to_string(range.kind));
      if (range.first + range.count > indices || range.texture >= static_cast<std::int32_t>(pictures)) return Result::failure(file.string() + ": part " + std::to_string(i) + " has a range outside it");
      part.ranges.push_back(range);
    }
    pack.parts.push_back(std::move(part));
  }
  if (!r.ok()) return Result::failure(file.string() + " ends early");
  addBrakeGlow(pack);
  return Result::success(std::move(pack));
}

namespace {

std::string trimmed(std::string text) {
  while (!text.empty() && (text.back() == '\r' || text.back() == '\n' || text.back() == ' ' || text.back() == '\t')) text.pop_back();
  std::size_t from = 0;
  while (from < text.size() && (text[from] == ' ' || text[from] == '\t')) ++from;
  return text.substr(from);
}

std::vector<ModLogo> g_logos;
std::vector<ModFamily> g_families;
std::vector<std::int32_t> g_rowStates;   // by family * 3 + column
std::filesystem::path g_progressFile;
std::vector<std::size_t> g_models;   // by family: the first family of the same car (`modModelRow`)
std::vector<std::size_t> g_paints;   // by first family: the family whose paint was picked last
bool g_paintsChanged = false;
constexpr const char* kPaintWord = "paint";   // progress.txt's line of a picked paint: this and the family's Standard pack
std::int32_t g_chosenRow = -1;
std::int32_t g_rivals = 1;
std::int32_t g_roadRumble = 100;   // options.txt `road_rumble = off | <percent>`
bool g_handlingOn = true;   // options.txt `rr2_handling = on | off`
std::int32_t g_logoSprite = -1;
constexpr std::int32_t kGameRows = 18;   // the game's six cars, a row a column

// `maker = 3` (a nameplate of the game) or `maker = AGE` (the logo mods/logos/AGE.klg, read once): the car's maker, -1 when the logo cannot be read.
std::int32_t makerOf(const std::filesystem::path& modsFolder, const std::string& value) {
  if (!value.empty() && value[0] >= '0' && value[0] <= '9') return std::atoi(value.c_str());
  for (std::size_t k = 0; k < g_logos.size(); ++k)
    if (g_logos[k].name == value) return kModMakerFirst + static_cast<std::int32_t>(k);
  std::ifstream in(modsFolder / "logos" / (value + ".klg"), std::ios::binary);
  std::vector<std::uint8_t> b((std::istreambuf_iterator<char>(in)), {});
  ModLogo logo;
  logo.name = value;
  if (b.size() >= 20 && std::memcmp(b.data(), "KLG1", 4) == 0) {
    std::int32_t h[4];
    std::memcpy(h, b.data() + 4, 16);
    logo.width = h[0], logo.height = h[1], logo.x = h[2], logo.y = h[3];
    const std::size_t n = std::size_t(logo.width) * std::size_t(logo.height) * 4;
    if (logo.width > 0 && logo.height > 0 && logo.width <= 512 && logo.height <= 512 && b.size() >= 20 + n) {
      logo.rgba.assign(b.begin() + 20, b.begin() + 20 + static_cast<std::ptrdiff_t>(n));
      g_logos.push_back(std::move(logo));
      return kModMakerFirst + static_cast<std::int32_t>(g_logos.size() - 1);
    }
  }
  std::fprintf(stderr, "kamata: mod maker logo %s: mods/logos/%s.klg is missing or damaged\n", value.c_str(), value.c_str());
  return -1;
}

const std::string& familyName(std::size_t family) { return g_cars[static_cast<std::size_t>(g_families[family].packs[0])].name; }
std::string rowKey(std::size_t family, std::int32_t column) { return familyName(family) + " " + std::to_string(column); }

// "fiera_0" of "fiera_0_r"; a name with no paint is itself.
std::string unpainted(const std::string& name) {
  const bool painted = name.size() > 2 && (name.ends_with("_s") || name.ends_with("_r") || name.ends_with("_z"));
  return painted ? name.substr(0, name.size() - 2) : name;
}

// A car's name without its paint's letter ("FIERA R" is "FIERA").
std::string unpaintedTitle(const std::string& name) {
  const std::size_t n = name.size();
  return n > 2 && name[n - 2] == ' ' && std::string_view("SRZ").find(name[n - 1]) != std::string_view::npos ? name.substr(0, n - 2) : name;
}

// "V6 4.0 TURBO" is "4.0 liter V6 TURBO", "I4 1.0" "1.0 liter inline 4 cylinder" and "FLAT 2 0.6" "0.6 liter flat 2".
std::string engineWords(const std::string& name) {
  std::istringstream words(name);
  std::string layout, size, rest, word;
  words >> layout;
  const bool digits = layout.size() > 1 && layout.find_first_not_of("0123456789", 1) == std::string::npos;
  if (digits && (layout[0] == 'I' || layout[0] == 'L')) layout = "inline " + layout.substr(1) + " cylinder";
  else if (layout == "FLAT" && words >> word) layout = "flat " + word;
  else if (layout.starts_with("FLAT")) layout = "flat " + layout.substr(4);
  while (words >> word) {
    if (size.empty() && word.find('.') != std::string::npos && word.find_first_not_of("0123456789.") == std::string::npos) size = word + " liter ";
    else rest += " " + word;
  }
  return size + layout + rest;
}

// Each car's text for its engine, in the game's words. A duel's car is of no class.
void wordEngines() {
  for (ModCarPack& car : g_cars) {
    if (car.engineName.empty()) continue;
    std::string name = car.displayName;
    if (name.ends_with('+')) name.pop_back();   // ("FIERA R+", an EXTRA car's)
    car.engineText = unpaintedTitle(name) + "'s " + (car.duelOnly ? "" : car.baseRow % 3 == 0 ? "STANDARD class " : "EXTRA class ") + engineWords(car.engineName) + " engine.";
  }
}

// Which families are one car, and one name and one power for its paints (the powers' mean): the paint is a choice of looks.
void groupPaints() {
  g_models.clear();
  for (std::size_t f = 0; f < g_families.size(); ++f) {
    std::size_t first = 0;
    while (first < f && unpainted(familyName(first)) != unpainted(familyName(f))) ++first;
    g_models.push_back(first);
  }
  for (std::size_t model = 0; model < g_families.size(); ++model) {
    if (g_models[model] != model) continue;
    for (std::size_t c = 0; c < 3; ++c) {
      float sum = 0.0f, count = 0.0f;
      const auto each = [&](auto&& act) {
        for (std::size_t f = model; f < g_families.size(); ++f)
          if (g_models[f] == model) act(g_cars[static_cast<std::size_t>(g_families[f].packs[c])]);
      };
      each([&](const ModCarPack& pack) { sum += pack.power, count += 1.0f; });
      each([&](ModCarPack& pack) {
        pack.power = sum / count;
        if (count > 1.0f) pack.displayName = unpaintedTitle(pack.displayName);
      });
    }
  }
}

constexpr const char* kOnlyHere = "only_here";   // cars.txt's word (`ModCarPack::onlyHere`)
constexpr const char* kOpenedBy = "opened_by";   // cars.txt's key (`ModFamily::openedBy`)
constexpr const char* kOpenedByTour = "opened_by_tour";   // the same of `ModFamily::openedByTour`

void checkOpeners() {
  for (const ModFamily& family : g_families) {
    if (family.openedBy.empty() || family.openedBy == kOpenedByDuel) continue;
    bool known = false;
    for (std::int32_t row = 0; row < kGameRows; ++row) known = known || gameCarName(row) == family.openedBy;
    for (std::size_t f = 0; f < g_families.size(); ++f) known = known || unpainted(familyName(f)) == family.openedBy;
    if (!known) std::fprintf(stderr, "kamata: mods/cars.txt: opened_by = %s is no car: nothing opens %s\n", family.openedBy.c_str(), g_cars[static_cast<std::size_t>(family.packs[0])].name.c_str());
  }
}

void saveProgress() {
  if (g_progressFile.empty()) return;
  std::error_code ignored;   // (a folder that cannot be made: the file is not written, as ever)
  std::filesystem::create_directories(g_progressFile.parent_path(), ignored);
  std::ofstream out(g_progressFile);
  out << "; RR2 mod: the families' progression (standard pack, column 0 Standard / 1 Extra / 2 Oval, state 0 locked / 1 available / 2 won)\n";
  for (std::size_t f = 0; f < g_families.size(); ++f)
    for (std::int32_t c = 0; c < 3; ++c) out << rowKey(f, c) << " " << g_rowStates[f * 3 + static_cast<std::size_t>(c)] << "\n";
  for (std::size_t f = 0; f < g_families.size(); ++f)
    if (g_models[f] == f && modPaintRows(modRowOf(static_cast<std::int32_t>(f), 0)).size() > 1) out << kPaintWord << " " << familyName(g_paints[f]) << "\n";
}

void loadProgress(const std::filesystem::path& file) {
  g_progressFile = file;
  g_rowStates.assign(g_families.size() * 3, 0);
  for (std::size_t f = 0; f < g_families.size(); ++f)
    if (g_families[f].rr2Class <= 1 && g_families[f].openedBy.empty()) g_rowStates[f * 3] = 2;
  std::ifstream in(file);
  std::string line;
  std::vector<std::string> picked;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == ';') continue;
    std::istringstream words(line);
    std::string name;
    if (std::istringstream paint(line); paint >> name && name == kPaintWord && paint >> name) {
      picked.push_back(name);
      continue;
    }
    std::int32_t column = 0, state = 0;
    if (!(words >> name >> column >> state) || column < 0 || column > 2) continue;
    for (std::size_t f = 0; f < g_families.size(); ++f)
      if (familyName(f) == name) g_rowStates[f * 3 + static_cast<std::size_t>(column)] = std::clamp(state, 0, 2);
  }
  // The paint of each car: the one picked, else (a progress from before the paints were one car) the one the player got furthest with.
  g_paints = g_models;
  g_paintsChanged = false;
  const auto progressOf = [](std::size_t f) { return g_rowStates[f * 3] + g_rowStates[f * 3 + 1] + g_rowStates[f * 3 + 2]; };
  for (std::size_t f = 0; f < g_families.size(); ++f)
    if (std::size_t& paint = g_paints[g_models[f]]; progressOf(f) > progressOf(paint)) paint = f;
  for (std::size_t f = 0; f < g_families.size(); ++f)
    if (std::find(picked.begin(), picked.end(), familyName(f)) != picked.end()) g_paints[g_models[f]] = f;
}

// mods/engines/<name>.kme (KME1): red rev, max rev (f32 each); the samples (u32 frames, i32 loop start or -1, the frames as i16, padded to 4 bytes); the layers (i32 set, part, tone;
// i16 pitch note, pitch span, then 48 i16: the pitch curve's revs and values, the volume curve's revs and values).
std::int32_t loadEngineSound(const std::filesystem::path& modsFolder, const std::string& name) {
  for (std::size_t k = 0; k < g_engineSounds.size(); ++k)
    if (g_engineSounds[k].name == name) return static_cast<std::int32_t>(k);
  std::ifstream in(modsFolder / "engines" / (name + ".kme"), std::ios::binary);
  std::vector<std::uint8_t> b((std::istreambuf_iterator<char>(in)), {});
  std::size_t at = 4;
  bool bad = b.size() < 16 || std::memcmp(b.data(), "KME1", 4) != 0;
  const auto take = [&](void* out, std::size_t n) {
    if (bad || at + n > b.size()) { bad = true; return; }
    std::memcpy(out, b.data() + at, n);
    at += n;
  };
  ModEngineSound sound;
  sound.name = name;
  take(&sound.redRev, 4);
  take(&sound.maxRev, 4);
  std::uint32_t count = 0;
  take(&count, 4);
  for (std::uint32_t i = 0; i < count && !bad && count < 64; ++i) {
    std::uint32_t frames = 0;
    std::int32_t loop = -1;
    take(&frames, 4);
    take(&loop, 4);
    if (bad || frames > 4'000'000) { bad = true; break; }
    SoundSample sample;
    sample.frames.resize(frames);
    take(sample.frames.data(), frames * 2u);
    at += (frames * 2u) % 4u;
    if (loop >= 0 && static_cast<std::uint32_t>(loop) < frames) sample.loopStart = static_cast<std::uint32_t>(loop);
    sound.samples.push_back(std::move(sample));
  }
  take(&count, 4);
  for (std::uint32_t i = 0; i < count && !bad && count <= 32; ++i) {
    ModEngineLayer layer;
    take(&layer.set, 4);
    take(&layer.part, 4);
    take(&layer.tone, 4);
    take(&layer.pitchNote, 2);
    take(&layer.pitchSpan, 2);
    take(layer.pitchRevs.data(), 24);
    take(layer.pitchValues.data(), 24);
    take(layer.volumeRevs.data(), 24);
    take(layer.volumeValues.data(), 24);
    if (layer.set < 0 || layer.set > 1 || layer.part < 0 || layer.part > 15 || layer.tone < 0 || static_cast<std::size_t>(layer.tone) >= sound.samples.size()) bad = true;
    sound.layers.push_back(layer);
  }
  if (bad || sound.layers.empty() || sound.redRev <= 0 || sound.maxRev <= 0) {
    std::fprintf(stderr, "kamata: mod engine sound %s: not a KME1 file this reads; the car keeps its base car's sound\n", name.c_str());
    return -1;
  }
  g_engineSounds.push_back(std::move(sound));
  return static_cast<std::int32_t>(g_engineSounds.size() - 1);
}

// car.txt: `name = FIERA`, `team = SHOOTAWAY`, `base_row = 0`, `maker = 0` (the nameplate), `description = ...` (lines starting with ';' or '#' are comments).
void readMenuFacts(const std::filesystem::path& file, ModCarPack& pack) {
  pack.displayName = pack.name;
  std::ifstream in(file);
  std::string line;
  while (std::getline(in, line)) {
    line = trimmed(line);
    if (line.empty() || line[0] == ';' || line[0] == '#') continue;
    const std::size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = trimmed(line.substr(0, eq)), value = trimmed(line.substr(eq + 1));
    if (key == "name") pack.displayName = value;
    else if (key == "team") pack.team = value;
    else if (key == "base_row") pack.baseRow = std::atoi(value.c_str());
    else if (key == "maker") pack.maker = makerOf(file.parent_path().parent_path().parent_path(), value);
    else if (key == "description") pack.description = value;
    else if (key == "engine") pack.engineName = value;
    else if (key == "engine_code") pack.engineCode = value;
    else if (key == "exhaust") {
      std::string item;
      std::istringstream all{value};
      while (std::getline(all, item, ',')) {
        std::istringstream in{item};
        std::array<float, 3> tip{};
        if (in >> tip[0] >> tip[1] >> tip[2]) pack.exhausts.push_back(tip);
      }
    }
    else if (key == "engine_cc") pack.engineCc = std::atoi(value.c_str());
    else if (key == "paint") {
      if (const std::uint32_t colour = static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 16)); value.size() == 6)
        pack.paint = {static_cast<std::uint8_t>(colour >> 16), static_cast<std::uint8_t>(colour >> 8), static_cast<std::uint8_t>(colour)};
    }
    else if (key == "lamp") {
      std::istringstream in{value};
      if (std::array<float, 3> at{}; in >> at[0] >> at[1] >> at[2]) pack.lamp = at;
    }
    else if (key == "lower") pack.lower = static_cast<float>(std::atof(value.c_str()));
    else if (key == "redline") pack.redline = static_cast<float>(std::atof(value.c_str()));
    else if (key == "power") pack.power = static_cast<float>(std::atof(value.c_str()));
    else if (key == "engine_sound") pack.engineSound = loadEngineSound(file.parent_path().parent_path().parent_path(), value);
    else if (key == "engine_model") pack.engineModel = loadModEngineModel(file.parent_path().parent_path().parent_path(), value);
    else if (key == "handling") {
      std::string error;
      pack.handling = parseModHandling(value, error);
      if (!pack.handling) std::fprintf(stderr, "kamata: mod car %s: handling: %s; it drives as its base row's car\n", pack.name.c_str(), error.c_str());
    }
    else if (key == "engine_sound_ai") pack.engineSoundAi = loadEngineSound(file.parent_path().parent_path().parent_path(), value);
  }
}

constexpr const char* kSongReadme =
    "YOUR OWN MUSIC\n"
    "==============\n"
    "\n"
    "1. Copy your songs into this folder: .mp3, .ogg (Vorbis), .flac or .wav. Folders inside it are fine.\n"
    "2. Start the game again.\n"
    "\n"
    "They come after the game's own tracks, wherever you choose the music: on the course screen before a race (left and right)\n"
    "and on the sound page of the pause menu. RANDOM plays them too.\n"
    "\n"
    "- The title and the artist come from the song's tags. Without tags, name the file \"Artist - Title.mp3\".\n"
    "- The game's letters have no Japanese, Cyrillic and so on: such a title is taken from the file's name instead.\n"
    "- The volume is evened out with the game's music, and a song starts over when it ends.\n"
    "- Up to 148 songs beside the music of Ridge Racers 2.\n"
    "- A song is missing? kamata.log, beside kamata.exe, says why (look for \"custom music\").\n"
    "- Online, each player hears the music of their own game.\n"
    "\n"
    "\n"
    "SUAS MUSICAS\n"
    "============\n"
    "\n"
    "1. Copie as suas musicas para esta pasta: .mp3, .ogg (Vorbis), .flac ou .wav. Pode usar subpastas.\n"
    "2. Abra o jogo de novo.\n"
    "\n"
    "Elas aparecem depois das musicas do jogo: na tela da pista, antes da corrida (esquerda e direita), e na pagina de som da pausa.\n"
    "O titulo e o artista vem das tags do arquivo. Sem tags, use o nome \"Artista - Titulo.mp3\".\n"
    "Faltou alguma? O kamata.log diz o motivo (procure \"custom music\").\n";

// The player's songs, wherever they lie under `folder`. One that would not play is left out, and said.
void readSongs(const std::filesystem::path& folder) {
  std::error_code error;
  std::vector<std::pair<std::string, std::filesystem::path>> files;   // by the name in small letters, the same order on every PC
  for (auto at = std::filesystem::recursive_directory_iterator(folder, std::filesystem::directory_options::skip_permission_denied, error); !error && at != std::filesystem::recursive_directory_iterator(); at.increment(error)) {
    std::error_code unread;
    if (!at->is_regular_file(unread) || !isSongFile(at->path())) continue;
    std::string key;
    for (const char8_t c : at->path().lexically_relative(folder).generic_u8string()) key.push_back(static_cast<char>(c < 0x80 ? std::tolower(static_cast<int>(c)) : c));
    files.emplace_back(std::move(key), at->path());
  }
  std::sort(files.begin(), files.end());
  std::size_t taken = 0;
  for (const auto& [name, file] : files) {
    if (g_tracks.size() >= kMaxModTracks) {
      std::fprintf(stderr, "kamata: custom music: only %zu songs are taken; %s and those after it are left out\n", taken, name.c_str());
      break;
    }
    const auto tags = inspectSong(file);
    if (!tags.ok()) {
      std::fprintf(stderr, "kamata: custom music: %s is left out: %s\n", name.c_str(), tags.error.c_str());
      continue;
    }
    const SongTags names = songNames(tags.value, file);
    g_tracks.push_back({.title = names.title, .artist = names.artist, .file = file, .song = true, .gain = std::make_shared<std::atomic<float>>(0.0f)});
    std::printf("custom music: %s is \"%s\" by \"%s\"\n", name.c_str(), names.title.c_str(), names.artist.c_str());
    ++taken;
  }
}

std::int32_t loadPack(const std::filesystem::path& modsFolder, const std::string& name) {
  for (std::size_t k = 0; k < g_cars.size(); ++k)
    if (g_cars[k].name == name) return static_cast<std::int32_t>(k);
  if (g_cars.size() >= kMostModCars) {
    std::fprintf(stderr, "kamata: mod car %s: only %zu mod cars are taken\n", name.c_str(), kMostModCars);
    return -1;
  }
  auto pack = readModCarPack(modsFolder / "cars" / name / "car.kmc");
  if (!pack.ok()) {
    std::fprintf(stderr, "kamata: mod car %s: %s\n", name.c_str(), pack.error.c_str());
    return -1;
  }
  readMenuFacts(modsFolder / "cars" / name / "car.txt", pack.value);
  g_cars.push_back(std::move(pack.value));
  return static_cast<std::int32_t>(g_cars.size() - 1);
}

}  // namespace

void measureSong(const ModTrack& track, std::span<const std::uint8_t> bytes) {
  if (track.song && track.gain->load() == 0) track.gain->store(songGain(bytes));
}

void makeSongFolder(const std::filesystem::path& modsFolder) {
  std::error_code error;
  const std::filesystem::path folder = modsFolder / kSongFolder;
  if (!std::filesystem::is_directory(modsFolder, error) || std::filesystem::exists(folder, error) || !std::filesystem::create_directory(folder, error)) return;
  std::ofstream(folder / "README.txt") << kSongReadme;
}

void configureModCars(const std::filesystem::path& modsFolder) {
  g_cars.clear();
  g_engineSounds.clear();
  clearModEngineModels();
  g_tracks.clear();
  if (std::ifstream music{modsFolder / "music.txt"}) {
    std::string line;
    std::map<std::string, std::string> artists;   // by the file's name without its extension
    while (std::getline(music, line)) {
      line = trimmed(line);
      const std::size_t eq = line.find('=');
      if (line.empty() || line[0] == ';' || line[0] == '#' || eq == std::string::npos) continue;
      if (const std::filesystem::path name = trimmed(line.substr(0, eq)); name.extension() == ".artist") {
        artists[name.stem().string()] = trimmed(line.substr(eq + 1));
        continue;
      }
      ModTrack track;
      track.file = modsFolder / "music" / trimmed(line.substr(0, eq));
      track.title = trimmed(line.substr(eq + 1));
      std::error_code error;
      track.bytes = std::filesystem::file_size(track.file, error);
      if (error || track.bytes < 0x800 || track.bytes % 0x200 != 0) {
        std::fprintf(stderr, "kamata: mod music %s: missing or not a stream of whole rows; left out\n", track.file.string().c_str());
        continue;
      }
      g_tracks.push_back(std::move(track));
    }
    for (ModTrack& track : g_tracks)
      if (const auto artist = artists.find(track.file.stem().string()); artist != artists.end()) track.artist = artist->second;
    std::printf("mods: %zu music tracks\n", g_tracks.size());
  }
  readSongs(modsFolder / kSongFolder);
  g_logos.clear();
  g_chosenRow = -1;
  g_rivals = 1;
  g_handlingOn = true;
  g_roadRumble = 100;
  if (std::ifstream options{modsFolder / "options.txt"}) {
    std::string line;
    while (std::getline(options, line)) {
      line = trimmed(line);
      const std::size_t eq = line.find('=');
      if (line.empty() || line[0] == ';' || line[0] == '#' || eq == std::string::npos) continue;
      const std::string key = trimmed(line.substr(0, eq)), value = trimmed(line.substr(eq + 1));
      if (key == "rivals") g_rivals = value == "off" ? 0 : value == "all" ? 2 : 1;
      if (key == "rr2_handling") g_handlingOn = value != "off";
      if (key == "road_rumble") g_roadRumble = value == "on" ? 100 : std::clamp(std::atoi(value.c_str()), 0, 200);   // (off reads as 0)
    }
  }
  g_test = -1;
  g_families.clear();
  if (std::ifstream list{modsFolder / "cars.txt"}) {
    std::string line;
    while (std::getline(list, line)) {
      line = trimmed(line);
      if (line.empty() || line[0] == ';' || line[0] == '#') continue;
      ModFamily family;
      const bool onlyHere = line.find(kOnlyHere) != std::string::npos;
      if (const std::size_t at = line.find(kOpenedByTour); at != std::string::npos) {   // to the line's end: read and cut off before the other keys
        const std::string tour = line.substr(at, line.find(kOnlyHere, at) - at);
        if (const std::size_t eq = tour.find('='); eq != std::string::npos) family.openedByTour = trimmed(tour.substr(eq + 1));
        line.resize(at);
      }
      std::vector<std::string> names;
      std::string word;
      std::istringstream words(line.substr(0, std::min({line.find("after"), line.find("class"), line.find(kOpenedBy), line.find(kOnlyHere)})));
      while (words >> word) names.push_back(word);
      if (const std::size_t at = line.find("after"); at != std::string::npos) {
        const std::size_t eq = line.find('=', at);
        if (eq != std::string::npos) family.after = std::atoi(line.c_str() + eq + 1);
      }
      if (const std::size_t at = line.find("class"); at != std::string::npos) {
        const std::size_t eq = line.find('=', at);
        if (eq != std::string::npos) family.rr2Class = std::atoi(line.c_str() + eq + 1);
      }
      if (const std::size_t at = line.find(kOpenedBy); at != std::string::npos) {
        const std::size_t eq = line.find('=', at);
        if (eq != std::string::npos) std::istringstream(line.substr(eq + 1)) >> family.openedBy;
      }
      if (names.empty()) continue;
      for (std::size_t c = 0; c < 3; ++c) family.packs[c] = loadPack(modsFolder, names[std::min(c, names.size() - 1)]);
      if (family.packs[0] < 0) continue;
      for (std::size_t c = 1; c < 3; ++c) if (family.packs[c] < 0) family.packs[c] = family.packs[0];
      for (std::size_t c = 1; c < 3; ++c) {   // an EXTRA car whose own row is a STANDARD one's would be a STANDARD rival on the grid: its place in the list says what it is
        ModCarPack& pack = g_cars[static_cast<std::size_t>(family.packs[c])];
        if (family.packs[c] != family.packs[0] && pack.baseRow >= 0 && pack.baseRow % 3 == 0) ++pack.baseRow;
      }
      if (family.openedBy == kOpenedByDuel)
        for (const std::int32_t pack : family.packs) g_cars[static_cast<std::size_t>(pack)].duelOnly = true;
      if (onlyHere)
        for (const std::int32_t pack : family.packs) g_cars[static_cast<std::size_t>(pack)].onlyHere = true;
      g_families.push_back(family);
    }
  }
  groupPaints();
  wordEngines();
  checkOpeners();
  loadProgress(modsFolder / "progress.txt");
  if (std::ifstream test{modsFolder / "test_car.txt"}) {
    std::string name;
    std::getline(test, name);
    name = trimmed(name);
    if (!name.empty()) g_test = loadPack(modsFolder, name);
  }
  const auto plates = readCarNumberPlates(modsFolder / "number_plates.txt");
  for (ModCarPack& car : g_cars) if (const auto own = plates.find(car.name); own != plates.end()) car.numberPlates = own->second;
  for (std::size_t k = 0; k < g_cars.size(); ++k)
    std::printf("mods: car %zu is %s (%s, %s), base model %d, base row %d, maker %d, description %zu chars\n", k, g_cars[k].name.c_str(), g_cars[k].displayName.c_str(), g_cars[k].team.c_str(), g_cars[k].baseModel, g_cars[k].baseRow, g_cars[k].maker, g_cars[k].description.size());
  if (g_test >= 0) std::printf("mods: the first player's car is drawn as the mod car %s (test_car.txt)\n", g_cars[static_cast<std::size_t>(g_test)].name.c_str());
}

const std::vector<ModCarPack>& modCars() { return g_cars; }
const std::vector<ModTrack>& modTracks() { return g_tracks; }
const ModTrack* modTrackOfEntry(std::uint32_t entry) {
  const std::uint32_t first = static_cast<std::uint32_t>(kModStreamIdFirst - 1);
  return entry >= first && entry - first < g_tracks.size() ? &g_tracks[entry - first] : nullptr;
}
int modSongCount() { return static_cast<int>(std::count_if(g_tracks.begin(), g_tracks.end(), [](const ModTrack& track) { return track.song; })); }
std::vector<std::uint8_t> readModTrack(const ModTrack& track) {
  if (track.song) return readSongFile(track.file);
  std::ifstream in(track.file, std::ios::binary);
  return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), {});
}
const ModEngineSound* modEngineSound(std::int32_t index) { return index >= 0 && static_cast<std::size_t>(index) < g_engineSounds.size() ? &g_engineSounds[static_cast<std::size_t>(index)] : nullptr; }
const std::vector<ModLogo>& modLogos() { return g_logos; }
std::int32_t modRivals() { return g_rivals; }
bool modHandlingOn() { return g_handlingOn; }
std::int32_t modSheetRow(const ModCarPack* pack, std::int32_t row) {
  constexpr std::int32_t kClasses = 6, kColumns = 3;
  if (!g_handlingOn || pack == nullptr || !pack->handling || row < 0 || row >= kClasses * kColumns) return row;
  return row / kClasses * kClasses + pack->handling->carClass;
}
void setModTopSpeedShare(std::size_t pack, std::size_t column, float share) {
  if (pack < g_cars.size() && column < g_cars[pack].topSpeedShare.size()) g_cars[pack].topSpeedShare[column] = share;
}
std::int32_t modRoadRumble() { return g_roadRumble; }
void setModMakerSpriteBase(std::int32_t firstSprite) { g_logoSprite = firstSprite; }
std::int32_t modMakerSprite(std::int32_t maker) {
  const std::int32_t k = maker - kModMakerFirst;
  return g_logoSprite >= 0 && k >= 0 && static_cast<std::size_t>(k) < g_logos.size() ? g_logoSprite + k : -1;
}
const std::vector<ModFamily>& modFamilies() { return g_families; }
std::int32_t modPackOfRow(std::int32_t row) { return isModCarRow(row) ? g_families[static_cast<std::size_t>(modFamilyOfRow(row))].packs[modColumnOfRow(row)] : -1; }
const ModCarPack* modCarOfRow(std::int32_t row) { return modCar(modPackOfRow(row)); }
std::int32_t modBaseRowOfRow(std::int32_t row) {
  if (!isModCarRow(row)) return -1;
  const ModCarPack* standard = modCar(g_families[static_cast<std::size_t>(modFamilyOfRow(row))].packs[0]);
  return standard != nullptr ? standard->baseRow - standard->baseRow % 3 + modColumnOfRow(row) : -1;   // (a duel's car has one pack for all, whose own row is the EXTRA one)
}
std::int32_t modModelRow(std::int32_t row) {
  return isModCarRow(row) ? modRowOf(static_cast<std::int32_t>(g_models[static_cast<std::size_t>(modFamilyOfRow(row))]), modColumnOfRow(row)) : row;
}
std::vector<std::int32_t> modPaintRows(std::int32_t row) {
  if (!isModCarRow(row)) return {row};
  std::vector<std::int32_t> rows;
  for (std::size_t f = 0; f < g_models.size(); ++f)
    if (g_models[f] == g_models[static_cast<std::size_t>(modFamilyOfRow(row))]) rows.push_back(modRowOf(static_cast<std::int32_t>(f), modColumnOfRow(row)));
  return rows;
}
std::int32_t modPaintRow(std::int32_t row) {
  return isModCarRow(row) ? modRowOf(static_cast<std::int32_t>(g_paints[g_models[static_cast<std::size_t>(modFamilyOfRow(row))]]), modColumnOfRow(row)) : row;
}
void pickModPaint(std::int32_t row) {
  if (!isModCarRow(row) || modPaintRow(row) == row) return;
  const std::size_t family = static_cast<std::size_t>(modFamilyOfRow(row));
  g_paints[g_models[family]] = family;
  g_paintsChanged = true;
}
void saveModPaints() {
  if (!g_paintsChanged) return;
  g_paintsChanged = false;
  saveProgress();
}

std::filesystem::path modCareerFolder(const std::filesystem::path& modsFolder, std::uint32_t career) {
  if (career == 0) return modsFolder;
  char id[9];
  std::snprintf(id, sizeof id, "%08x", static_cast<unsigned>(career));
  return modsFolder / "careers" / id;
}
void loadModProgress(const std::filesystem::path& folder) {
  loadProgress(folder / "progress.txt");
  g_chosenRow = -1;   // the car another career chose
}

std::int32_t modRowState(std::int32_t row) {
  if (!isModCarRow(row)) return 0;
  std::int32_t best = 0;
  for (const std::int32_t paint : modPaintRows(row)) best = std::max(best, g_rowStates[static_cast<std::size_t>(paint - kFirstModCarRow)]);
  return best;
}

namespace {

// The locked cars whose `opened_by` is `name`, available from now on in the winner's paint (the `paint`-th; a car with fewer, its last). The first of them, or -1.
std::int32_t openCarsOf(std::string_view name, std::size_t paint) {
  std::int32_t first = -1;
  for (std::size_t f = 0; f < g_families.size(); ++f) {
    const std::int32_t row = modRowOf(static_cast<std::int32_t>(f), 0);
    if (g_families[f].byTour || g_families[f].openedBy != name || modRowState(row) > 0) continue;   // (a car's other paints share the state: open already)
    const std::vector<std::int32_t> paints = modPaintRows(row);
    const std::int32_t opened = paints[std::min(paint, paints.size() - 1)];
    g_rowStates[static_cast<std::size_t>(opened - kFirstModCarRow)] = 1;
    if (first < 0) first = opened;
  }
  return first;
}

}  // namespace

std::string_view gameCarName(std::int32_t row) {
  static constexpr std::array<std::string_view, 6> kNames = {"fiaro", "toreador", "solare", "fortune", "mercurio", "eo"};
  return row >= 0 && row < kGameRows ? kNames[static_cast<std::size_t>(row / 3)] : std::string_view();
}

std::int32_t claimGameWin(std::int32_t row) {
  const std::string_view name = gameCarName(row);
  if (name.empty()) return -1;
  const std::int32_t opened = openCarsOf(name, 0);
  if (opened >= 0) saveProgress();
  return opened;
}

std::int32_t claimModWin(std::int32_t row) {
  if (!isModCarRow(row)) return -1;
  const std::size_t i = static_cast<std::size_t>(row - kFirstModCarRow);
  const std::size_t f = i / 3;
  const std::size_t c = i % 3;
  // The car the win opens, for the new car turntable: one whose `opened_by` names the winner or the next RR2 class's (first), else the next column's; -1 when nothing new opened. (The first class's
  // Standard cars start at 2 unless they name what opens them, so the winner's own
  // state says nothing about what the win opened.)
  std::int32_t opened = -1, openedColumn = -1;
  g_rowStates[i] = 2;
  if (c < 2 && modRowState(row + 1) < 1) {
    g_rowStates[i + 1] = 1;
    openedColumn = row + 1;
  }
  // the next RR2 class's family in the same place (the n-th family of this class opens the n-th of the next)
  std::size_t place = 0;
  for (std::size_t g = 0; g < f; ++g) place += g_families[g].rr2Class == g_families[f].rr2Class ? 1 : 0;
  for (std::size_t g = 0, n = 0; g < g_families.size(); ++g) {
    if (g_families[g].rr2Class != g_families[f].rr2Class + 1) continue;
    if (n++ != place || !g_families[g].openedBy.empty() || g_families[g].byTour) continue;
    if (const std::int32_t next = modRowOf(static_cast<std::int32_t>(g), 0); modRowState(next) < 1) {
      g_rowStates[g * 3] = 1;
      opened = next;
    }
  }
  const std::vector<std::int32_t> paints = modPaintRows(row);
  const std::int32_t named = openCarsOf(unpainted(familyName(f)), static_cast<std::size_t>(std::find(paints.begin(), paints.end(), row) - paints.begin()));
  saveProgress();
  return named >= 0 ? named : opened >= 0 ? opened : openedColumn;
}

std::int32_t claimDuelWin(std::string_view pack) {
  for (std::size_t f = 0; f < g_families.size(); ++f) {
    if (g_families[f].openedBy != kOpenedByDuel || familyName(f) != pack) continue;
    const std::int32_t row = modRowOf(static_cast<std::int32_t>(f), 1);
    if (modRowState(row) > 1) return -1;
    g_rowStates[f * 3 + 1] = g_rowStates[f * 3 + 2] = 2;
    saveProgress();
    return row;
  }
  return -1;
}

void setOpeningTours(const std::vector<std::string>& tours) {
  for (ModFamily& family : g_families) {
    family.byTour = !family.openedByTour.empty() && std::find(tours.begin(), tours.end(), family.openedByTour) != tours.end();
    if (!family.byTour && !family.openedByTour.empty() && !tours.empty())
      std::fprintf(stderr, "kamata: mods/cars.txt: opened_by_tour = %s is no World Tour here: %s opens as if it named none\n", family.openedByTour.c_str(), g_cars[static_cast<std::size_t>(family.packs[0])].name.c_str());
  }
}

std::int32_t claimTourWin(std::string_view tour) {
  std::int32_t first = -1;
  bool changed = false;
  for (std::size_t f = 0; f < g_families.size(); ++f) {
    const std::int32_t row = modRowOf(static_cast<std::int32_t>(f), 0);
    if (!g_families[f].byTour || g_families[f].openedByTour != tour) continue;
    const std::int32_t before = modRowState(row);   // (the paints share it: only the car's first one is given)
    if (before > 1) continue;
    g_rowStates[f * 3] = 2;
    changed = true;
    if (before < 1 && first < 0) first = row;
  }
  if (changed) saveProgress();
  return first;
}

std::string tourCarName(std::string_view tour) {
  for (const ModFamily& family : g_families)
    if (family.byTour && family.openedByTour == tour) return g_cars[static_cast<std::size_t>(family.packs[0])].displayName;
  return {};
}

std::string modMakerName(const ModCarPack& pack) {
  static constexpr const char* kPlates[8] = {"KAMATA", "DANVER", "RIVELTA", "HIMMEL", "SOLDAT", "VECT", "JEGER", "NAMCO"};
  if (pack.maker >= kModMakerFirst && static_cast<std::size_t>(pack.maker - kModMakerFirst) < g_logos.size()) return g_logos[static_cast<std::size_t>(pack.maker - kModMakerFirst)].name;
  return pack.maker >= 0 && pack.maker < 8 ? kPlates[pack.maker] : std::string();
}

void setChosenModRow(std::int32_t row) { g_chosenRow = isModCarRow(row) ? row : -1; }
std::int32_t chosenModRow() { return g_chosenRow; }
std::int32_t chosenModCar() { return modPackOfRow(g_chosenRow); }
const ModCarPack* modCar(std::int32_t k) { return k >= 0 && static_cast<std::size_t>(k) < g_cars.size() ? &g_cars[static_cast<std::size_t>(k)] : nullptr; }
std::int32_t testModCarIndex() { return g_test; }
const ModCarPack* testModCar() { return modCar(g_test); }
const ModCarPack* modCarOfModel(std::int32_t model) { return isModCarModel(model) ? modCar(model - kFirstModCarModel) : nullptr; }

float modLowerOf(std::int32_t model) {
  const ModCarPack* pack = modCarOfModel(model);
  return pack != nullptr ? pack->lower * 16.0f : 0.0f;   // metres to the meshes' units
}

core::Mat4 modLowered(core::Mat4 pose, float lower) {
  const core::Vec4& down = pose.row[1];
  if (lower != 0.0f) pose.row[3] = {pose.row[3].x + down.x * lower, pose.row[3].y + down.y * lower, pose.row[3].z + down.z * lower, pose.row[3].w};
  return pose;
}

const std::string* modCarText(std::uint32_t id) {
  if (id < kModCarTextFirst) return nullptr;
  if (id >= kModEngineTextFirst) {
    const ModCarPack* engine = modCar(static_cast<std::int32_t>(id - kModEngineTextFirst));
    return engine != nullptr && !engine->engineText.empty() ? &engine->engineText : nullptr;
  }
  const ModCarPack* pack = modCar(static_cast<std::int32_t>(id - kModCarTextFirst));
  return pack != nullptr && !pack->description.empty() ? &pack->description : nullptr;
}

std::int32_t baseModelOf(std::int32_t model) {
  if (!isModCarModel(model)) return model;
  const ModCarPack* pack = modCarOfModel(model);
  return pack ? pack->baseModel : 0;
}

}  // namespace kamata::assets
