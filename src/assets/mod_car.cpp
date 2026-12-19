#include "assets/mod_car.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace kamata::assets {
namespace {

std::unique_ptr<ModCarPack> g_testCar;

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

}  // namespace

core::Outcome<ModCarPack> readModCarPack(const std::filesystem::path& file) {
  using Result = core::Outcome<ModCarPack>;
  std::ifstream in(file, std::ios::binary);
  if (!in) return Result::failure("cannot open " + file.string());
  const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  Reader r(bytes);
  if (bytes.size() < 4 || std::memcmp(bytes.data(), "KMC3", 4) != 0) return Result::failure(file.string() + " is not a car pack of this version (KMC3): convert it again");
  (void)r.get<std::uint32_t>();
  ModCarPack pack;
  pack.name = file.parent_path().filename().string();
  pack.baseModel = static_cast<std::int32_t>(r.get<std::uint32_t>());
  for (auto& anchor : pack.anchors) for (float& c : anchor) c = r.get<float>();
  pack.sideFirst = r.get<float>();
  pack.sideSecond = r.get<float>();
  pack.reachRear = r.get<float>();
  pack.reachFront = r.get<float>();
  const std::uint32_t pictures = r.get<std::uint32_t>();
  if (pictures > 256) return Result::failure(file.string() + ": " + std::to_string(pictures) + " pictures");
  for (std::uint32_t i = 0; i < pictures && r.ok(); ++i) {
    ModCarPicture p;
    p.width = r.get<std::uint32_t>();
    p.height = r.get<std::uint32_t>();
    if (p.width == 0 || p.height == 0 || p.width > 4096 || p.height > 4096 || !r.left(std::size_t{p.width} * p.height * 4)) return Result::failure(file.string() + ": picture " + std::to_string(i) + " is damaged");
    p.rgba.resize(std::size_t{p.width} * p.height);
    for (auto& texel : p.rgba) texel = r.get<std::uint32_t>();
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
      if (range.kind > 5) return Result::failure(file.string() + ": part " + std::to_string(i) + " has a range of kind " + std::to_string(range.kind));
      if (range.first + range.count > indices || range.texture >= static_cast<std::int32_t>(pictures)) return Result::failure(file.string() + ": part " + std::to_string(i) + " has a range outside it");
      part.ranges.push_back(range);
    }
    pack.parts.push_back(std::move(part));
  }
  if (!r.ok()) return Result::failure(file.string() + " ends early");
  return Result::success(std::move(pack));
}

void configureModCars(const std::filesystem::path& modsFolder) {
  g_testCar.reset();
  std::ifstream list(modsFolder / "test_car.txt");
  if (!list) return;
  std::string name;
  std::getline(list, name);
  while (!name.empty() && (name.back() == '\r' || name.back() == ' ' || name.back() == '\t')) name.pop_back();
  while (!name.empty() && (name.front() == ' ' || name.front() == '\t')) name.erase(name.begin());
  if (name.empty()) return;
  auto pack = readModCarPack(modsFolder / "cars" / name / "car.kmc");
  if (!pack.ok()) {
    std::fprintf(stderr, "kamata: mod car %s: %s\n", name.c_str(), pack.error.c_str());
    return;
  }
  g_testCar = std::make_unique<ModCarPack>(std::move(pack.value));
  std::printf("mods: the first player's car is drawn as the mod car %s (base model %d)\n", name.c_str(), g_testCar->baseModel);
}

const ModCarPack* testModCar() { return g_testCar.get(); }

std::int32_t baseModelOf(std::int32_t model) {
  if (!isModCarModel(model)) return model;
  return g_testCar ? g_testCar->baseModel : 0;
}

}  // namespace kamata::assets
