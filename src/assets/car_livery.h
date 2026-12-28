#pragma once
// The paint shop of the team career (RR2 project): a paint scheme in up to three colours and the sponsors' stickers, painted on a car's pictures at load. Nothing of a car's files changes.
//
// The scheme is laid out on the body in space (a stripe is so many units wide on the car, wherever its picture lies) and carried to the pictures through the shell's triangles, so one scheme fits every
// car. What it needs of a picture is how much paint a texel takes (its shading under the paint) and what is there without paint: a mod car's pack has both, a game car's come from its file painted
// white and painted black.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace kamata::assets {

using PaintColour = std::array<std::uint8_t, 3>;

// A sticker's picture, red in the low byte, alpha its cover.
struct LiverySticker {
  std::uint32_t width = 0, height = 0;
  std::vector<std::uint32_t> rgba;
};

// A livery as the menus and the race's selection hand it on: plain numbers. `scheme` -1: none, the car's own printed design.
struct LiveryPick {
  std::int32_t scheme = -1;
  std::array<PaintColour, 4> colours{};               // the fourth is a car design's only
  std::array<std::int32_t, 3> sponsors{-1, -1, -1};   // of `team::sponsors()`
  std::array<std::int32_t, 5> small{-1, -1, -1, -1, -1};   // those with a small contract
  std::int32_t wheels = -1;                           // the game's wheel type, 0 to 2; -1: the profile's
  friend bool operator==(const LiveryPick&, const LiveryPick&) = default;
};

struct CarLivery {
  std::int32_t scheme = 0;                    // of `liverySchemes`
  std::array<PaintColour, 4> colours{};
  std::int32_t wheels = -1;
  std::vector<const LiverySticker*> stickers;   // the sponsors', the first the most prominent
  std::vector<const LiverySticker*> marks;      // the small ones around them, all of one shape: as many as there is room for, the first ones first
};

std::span<const std::string_view> liverySchemes();   // their names
// Three of the schemes are the car's own designs, as the factory offers them (CAR DESIGN) and in four colours, their prints kept; on an RR2 car its S, R and Z. -1 for a scheme that is none.
inline constexpr std::int32_t kLiveryDesigns = 3;
std::int32_t liveryDesign(std::int32_t scheme);

// The schemes of the rival teams that have raced in the series' earlier games, near their own there: numbers apart from `liverySchemes`, which the paint shop offers and the saves keep.
enum TeamScheme : std::int32_t { kSchemeMappy = 100, kSchemePac, kSchemeDig, kSchemeSolvalou, kTeamSchemesEnd };

// What LiverySheet::kept says of a texel: a number's plate, with its digits; the ground round about it, where no sticker goes, but which is cleaned as the rest of the body; or the whole of both, where the digits have no plate of their own.
inline constexpr std::uint8_t kPlate = 1, kRound = 2, kUnplated = 3;

// A picture of the body.
struct LiverySheet {
  std::uint32_t width = 0, height = 0;
  std::vector<std::uint32_t> base;     // without paint
  std::vector<std::uint8_t> paint;     // how much of the paint's colour adds to a texel
  std::vector<std::uint8_t> kept;      // empty, or kPlate and the others round the numbers: no sticker covers them, and the cleaning leaves all but kRound
  std::vector<std::uint32_t> own{};      // empty, or the finished picture of a design whose paint takes more than one colour
  std::vector<std::uint8_t> printed{};   // empty, or where the designs' prints were (withoutPrints): 2 on them, 1 on the soft rim round them
  bool clean = false;                    // drawn without prints: nothing is to be cleared from it
};

// Marks a number's place in `kept`. Its `centre` and the ways from there to its right and lower edge are in shares of the picture's sides; the place reaches one number's height each way.
void markNumber(LiverySheet& sheet, const std::array<float, 2>& centre, const std::array<float, 2>& right, const std::array<float, 2>& down);

// The same picture of the car's other printed designs tells the prints from the car: where the designs differ, the texel that shows the most paint is the car's. Prints that lie over each other in every
// design are filled from the paint around them. `designs[0]` is the car's own.
LiverySheet withoutPrints(std::span<const LiverySheet> designs);

// The body as its maker drew it without prints (a pack's clean.kmb), with the numbers of `own` on it.
LiverySheet withNumbers(LiverySheet clean, const LiverySheet& own);

// A triangle of the painted shell, in the body's frame (1/16 m, y down, +z forward).
struct LiveryTriangle {
  std::uint32_t sheet = 0;
  std::array<std::array<float, 3>, 3> position{}, normal{};
  std::array<std::array<float, 2>, 3> uv{};
  bool nearest = true;   // of the body as it is drawn near by: the stickers' places are found on it
};
// A triangle of what else the car has near by (the glass, the lamps, the trim): it may stand before the shell.
using LiveryFacet = std::array<std::array<float, 3>, 3>;

// Where a sticker lies: a rectangle of a side seen square on, in the body's units, and how far that surface is from the viewer, at the nearest and at the farthest.
struct StickerPlace {
  enum class View { Left, Right, Hood, Roof, Tail } view = View::Left;
  float across = 0, down = 0, width = 0, height = 0;
  const LiverySticker* sticker = nullptr;
  float nearest = 0, farthest = 0;
};

// The sheets' pictures in the livery's paint. A sticker goes only where all of it lies on one even stretch of clear paint. `places`: when it holds a value, the stickers go there (a farther level of detail
// wears them as the nearest); else it takes the places found.
std::vector<std::vector<std::uint32_t>> paintLivery(std::span<const LiverySheet> sheets, std::span<const LiveryTriangle> triangles, std::span<const LiveryFacet> others, const CarLivery& livery, std::optional<std::vector<StickerPlace>>* places = nullptr);

}  // namespace kamata::assets
