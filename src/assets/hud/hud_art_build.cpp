#include "assets/hud/hud_art_build.h"

#include <cstdio>
#include <iterator>
#include <map>
#include <optional>
#include <algorithm>
#include <cmath>
#include <set>
#include "assets/course_pack.h"
#include "assets/mod_course.h"
#include <string>
#include <utility>

#include "assets/hud/hud_sheets.h"
#include "assets/hud/hud_sweep.h"
#include "assets/image_string.h"
#include "assets/menu/menu_colours.h"
#include "assets/texture/cpu_texture.h"
#include "assets/texture/register_texture.h"

namespace kamata::assets {
namespace {

// The memories a kind's pictures are in, in each fill: the panel files', the common file's and the race's course map.
struct Memories {
  HudSheets panels{0x00};
  HudSheets panelsOnes{0xFF};
  HudSheets litPanels{0x00};      // the panel files in the order a lit car leaves them
  HudSheets litPanelsOnes{0xFF};
  gs::ImageMemory common{0x00}, commonOnes{0xFF};
  gs::ImageMemory textSection{0x00}, textSectionOnes{0xFF};   // the common file's section that uploads the text's glyphs and palette
  gs::ImageMemory map{0x00}, mapOnes{0xFF};   // the course map's picture
  gs::ImageMemory signPanel{0x00}, signPanelOnes{0xFF};   // the common file's section that is the picture behind a sign
};

enum class Memory : std::uint32_t { Panels, Common, Map, LitPanels, Text, SignPanel, Tachometer };   // the memories a picture is read from (a picture is named by its memory and its register)
using KnownSheets = std::map<std::pair<Memory, std::uint64_t>, std::int32_t>;

// The picture of a font: the glyph cells and the palette are both written by one section of the common file (the text's: `commonTextSection`); the cells of the characters it uses must be
// the same in both fills.
core::Outcome<CpuTexture> fontPicture(const Memories& memories, const HudFont& font) {
  using Result = core::Outcome<CpuTexture>;
  const auto glyphs = readHudTexture(memories.textSection, font.texture);
  const auto glyphsOnes = readHudTexture(memories.textSectionOnes, font.texture);
  if (!glyphs.ok() || !glyphsOnes.ok()) return Result::failure("font " + std::to_string(font.id) + ": its texture register is not readable");
  if (!glyphs.value.indexed || !glyphsOnes.value.indexed || glyphs.value.width != glyphsOnes.value.width || glyphs.value.height != glyphsOnes.value.height) return Result::failure("font " + std::to_string(font.id) + ": its texture is not indexed");
  // The cells of the space to the underscore (digits, punctuation and the capitals, which the HUD's strings use): the section ends before the grid's last rows, so the cells of the lower
  // case are not written (observed: font 0x10).
  constexpr std::int32_t kWrittenCharacters = 0x40;
  const std::int32_t rows = (kWrittenCharacters + font.cellsPerRow - 1) / font.cellsPerRow;
  for (std::int32_t y = font.v; y < font.v + rows * font.cellHeight; ++y) {
    for (std::int32_t x = font.u; x < font.u + font.cellsPerRow * font.cellWidth; ++x) {
      if (x < 0 || y < 0 || x >= static_cast<std::int32_t>(glyphs.value.width) || y >= static_cast<std::int32_t>(glyphs.value.height)) return Result::failure("font " + std::to_string(font.id) + ": its grid is outside its texture");
      const std::size_t at = static_cast<std::size_t>(y) * glyphs.value.width + static_cast<std::size_t>(x);
      if (glyphs.value.indices[at] != glyphsOnes.value.indices[at]) return Result::failure("font " + std::to_string(font.id) + ": its grid is not wholly written by the common file's text section");
    }
  }
  if (glyphs.value.palette != glyphsOnes.value.palette) return Result::failure("font " + std::to_string(font.id) + ": its palette is not written by the common file's text section");
  return Result::success(glyphs.value);
}

// The index of the picture of `key` in `sheets`, added when it is not there yet.
std::int32_t internSheet(std::vector<HudSheet>& sheets, KnownSheets& known, const std::pair<Memory, std::uint64_t>& key, const CpuTexture& picture) {
  const auto found = known.find(key);
  if (found != known.end()) return found->second;
  sheets.push_back(sheetOfTexture(picture));
  return known[key] = static_cast<std::int32_t>(sheets.size()) - 1;
}

// The lit picture of a sprite: the unlit one's index when the two are the same texels (a sprite whose picture does not depend on the palette order), else its own picture. Both cases are remembered.
std::int32_t internLitSheet(std::vector<HudSheet>& sheets, KnownSheets& known, std::uint64_t texture, std::int32_t unlit, const CpuTexture& litPicture) {
  const auto key = std::make_pair(Memory::LitPanels, texture);
  const auto found = known.find(key);
  if (found != known.end()) return found->second;
  HudSheet lit = sheetOfTexture(litPicture);
  if (lit.rgba == sheets[static_cast<std::size_t>(unlit)].rgba) return known[key] = unlit;
  sheets.push_back(std::move(lit));
  return known[key] = static_cast<std::int32_t>(sheets.size()) - 1;
}

// The sign font read from the executable, its picture built and interned (`known` and `sheets` are the art's).
core::Outcome<HudFont> readHudFontArt(const Memories& memories, const ExecutableImage& image, const HudRelease& release, std::int32_t id, std::vector<HudSheet>& sheets, KnownSheets& known) {
  using Result = core::Outcome<HudFont>;
  auto font = readHudFont(image, release, id);
  if (!font.ok()) return Result::failure(font.error);
  const auto picture = fontPicture(memories, font.value);
  if (!picture.ok()) return Result::failure(picture.error);
  font.value.sheet = internSheet(sheets, known, {Memory::Text, font.value.texture}, picture.value);
  return font;
}

// A string of the executable the HUD draws: the shared reader's, refused when it is empty (`kLongestText` bytes at most).
core::Outcome<std::string> readHudString(ImageReader& reader, std::uint32_t address) {
  constexpr std::uint32_t kLongestText = 64;
  auto text = readImageString(reader, address, kLongestText);
  if (text.ok() && text.value.empty()) return core::Outcome<std::string>::failure("the string at " + std::to_string(address) + " is empty");
  return text;
}

// The signs' strings and the first-lap sign's rank: the entry of the rank table the menu's class and round name (`load::rankTableEntry`).
core::Status readHudSign(const ExecutableImage& image, const HudRelease& release, HudArt& art, std::uint32_t rankEntry) {
  if (rankEntry >= static_cast<std::uint32_t>(kRankTableEntries)) return core::failed("the rank table has " + std::to_string(kRankTableEntries) + " entries, not an entry " + std::to_string(rankEntry));
  ImageReader reader(image);
  const std::pair<std::string HudSignTexts::*, std::uint32_t> strings[] = {{&HudSignTexts::firstLap, release.firstLapText}, {&HudSignTexts::section, release.sectionText},
                                                                          {&HudSignTexts::warning, release.warningText}, {&HudSignTexts::countdown, release.countdownText},
                                                                          {&HudSignTexts::rival, release.rivalNameText}, {&HudSignTexts::raceInfo, release.raceInfoText}, {&HudSignTexts::raceInfoOther, release.raceInfoOtherText}};
  for (const auto& [member, address] : strings) {
    auto text = readHudString(reader, address);
    if (!text.ok()) return core::failed(text.error);
    art.signTexts.*member = std::move(text.value);
  }
  art.rankLimit = reader.s32(release.rankLimitTable + 4 * rankEntry);
  return reader.status();
}

// The panel behind a sign: its row, and its cell of the picture (written by one section of the common file, the same in both fills).
core::Status readHudSignPanelArt(const Memories& memories, const ExecutableImage& image, const HudRelease& release, HudArt& art, KnownSheets& known) {
  const auto row = readHudSignPanelRow(image, release);
  if (!row.ok()) return core::failed(row.error);
  HudSprite cell;
  cell.texture = row.value.texture;
  cell.u = row.value.u;
  cell.v = row.value.v;
  cell.width = row.value.width;
  cell.height = row.value.height;
  CpuTexture picture;
  if (!cellWritten(memories.signPanel, memories.signPanelOnes, cell, picture)) return core::failed("the sign's panel is not wholly written by the common file's section " + std::to_string(release.commonSignPanelSection));
  art.signPanel.row = row.value;
  art.signPanel.sheet = internSheet(art.sheets, known, {Memory::SignPanel, row.value.texture}, picture);
  return core::done();
}

// The pointer of a needle kind: the needle file's mesh and the hub the pointer turns about. Nothing for a kind with no needle file (the two-player kind).
core::Status readNeedle(GameFiles& game, const ExecutableImage& image, const HudRelease& release, const HudFiles& files, HudArt& art) {
  if (!files.firstIsNeedleFile()) return core::done();
  auto bytes = game.archive().readUnpacked(files.firstEntry);
  if (!bytes.ok()) return core::failed("the needle file: " + bytes.error);
  auto needle = readHudNeedleFile(bytes.value);
  if (!needle.ok()) return core::failed(needle.error);
  art.needle = std::move(needle.value);
  const auto hub = readHudNeedleHub(image, release, files);
  if (!hub.ok()) return core::failed(hub.error);
  art.hub = hub.value;
  return core::done();
}

// The text routine's fonts the HUD uses, each with its picture. The lap's "/" font of the two-player race (0x12) is the whole alphabet, in section 5 of the common file (found by playing every section and
// looking at the picture the font's register reads, 2026-11-13: sections 2 and 5 both write its cells, and only 5 is a font), not the text's section the other two are in; it is the last font, so the text
// memories are replaced in place.
core::Status readFonts(GameFiles& game, const ExecutableImage& image, const HudRelease& release, std::int32_t kind, Memories& memories, HudArt& art, KnownSheets& known) {
  std::vector<std::int32_t> ids = {kSignFont, kNameFont};
  if (kind == kTwoPlayerHudKind) ids.push_back(kSlashFont);
  for (const std::int32_t id : ids) {
    if (id == kSlashFont) {
      for (gs::ImageMemory* memory : {&memories.textSection, &memories.textSectionOnes}) {
        if (const core::Status s = composeHudCommonSection(game.archive(), release, release.commonAlphabetSection, *memory); !s.ok()) return s;
      }
    }
    auto font = readHudFontArt(memories, image, release, id, art.sheets, known);
    if (!font.ok()) return core::failed(font.error);
    art.fonts.push_back(font.value);
  }
  return core::done();
}

// The kind's own files and the common race sheet played into their memories, in both fills and in both light orders.
core::Status composeKindFiles(GameFiles& game, const HudRelease& release, const HudFiles& files, Memories& memories) {
  for (HudSheets* sheets : {&memories.panels, &memories.panelsOnes}) {
    if (const core::Status s = composeHudSheets(game.archive(), files, *sheets, HudLight::Unlit); !s.ok()) return s;
  }
  for (HudSheets* sheets : {&memories.litPanels, &memories.litPanelsOnes}) {
    if (const core::Status s = composeHudSheets(game.archive(), files, *sheets, HudLight::Lit); !s.ok()) return s;
  }
  for (gs::ImageMemory* common : {&memories.common, &memories.commonOnes}) {
    if (const core::Status s = composeHudCommonSheet(game.archive(), release, *common); !s.ok()) return s;
  }
  return core::done();
}

// Each sprite of the table cut from the memory whose block it names: its sheet and its lit sheet. A sprite no memory wrote keeps no sheet.
core::Status cutSprites(const std::vector<HudSprite>& table, const HudRelease& release, const Memories& memories, HudArt& art, KnownSheets& known) {
  struct Candidate {
    Memory memory;
    std::uint32_t baseBlock;   // the block this memory's sheets are on: a sprite on another block is not cut from it
    const gs::ImageMemory* zeros;
    const gs::ImageMemory* ones;
    const gs::ImageMemory* litZeros;   // the same files in the lit order (the panel files only)
    const gs::ImageMemory* litOnes;
  };
  const Candidate candidates[] = {{Memory::Panels, release.panelBaseBlock, &memories.panels.panels, &memories.panelsOnes.panels, &memories.litPanels.panels, &memories.litPanelsOnes.panels},
                                  // The tachometer file's pictures (the kinds with no needle file: the sweep sprite, the face's palettes): after the panel files, so that a cell they overwrite is theirs (the end of the frame's uploads), a cell
                                  // only the tachometer file writes is the tachometer's. For a needle kind this memory is untouched and writes no cell.
                                  {Memory::Tachometer, release.panelBaseBlock, &memories.panels.tachometer, &memories.panelsOnes.tachometer, &memories.litPanels.tachometer, &memories.litPanelsOnes.tachometer},
                                  {Memory::Common, release.commonBaseBlock, &memories.common, &memories.commonOnes, nullptr, nullptr},
                                  {Memory::Map, release.mapBaseBlock, &memories.map, &memories.mapOnes, nullptr, nullptr}};
  constexpr std::size_t kTachometerCandidate = 1;   // the second of the candidates, after the panels'
  art.sprites.resize(table.size());
  for (std::size_t i = 0; i < table.size(); ++i) {
    const HudSprite& sprite = table[i];
    HudArtSprite& out = art.sprites[i];
    out.x = sprite.x;
    out.y = sprite.y;
    out.u = sprite.u;
    out.v = sprite.v;
    out.width = sprite.width;
    out.height = sprite.height;
    // A sweep sprite is the tachometer file's even where a panel file wrote texels of the same blocks (kind 9's bar is the example: the panel file's reading of them is noise): the oracle's frames show the whole bar.
    const bool sweepSprite = static_cast<std::int32_t>(i) >= kFirstSweepSprite && static_cast<std::int32_t>(i) < kFirstSweepSprite + kSweepSpriteCount;
    for (std::size_t order = 0; order < std::size(candidates); ++order) {
      const std::size_t at = sweepSprite && order <= kTachometerCandidate ? kTachometerCandidate - order : order;   // the tachometer's memory first, then the panels'
      const Candidate& candidate = candidates[at];
      if (parseTextureRegister(sprite.texture).texelBlock != candidate.baseBlock) continue;
      CpuTexture picture;
      if (!cellWritten(*candidate.zeros, *candidate.ones, sprite, picture)) continue;
      out.sheet = internSheet(art.sheets, known, {candidate.memory, sprite.texture}, picture);
      out.litSheet = out.sheet;
      if (candidate.litZeros != nullptr) {
        CpuTexture litPicture;
        // Both orders play the same files, so a cell one wrote the other wrote too: a failure here is a bug of the files or of the order, not a sprite without a lit picture.
        if (!cellWritten(*candidate.litZeros, *candidate.litOnes, sprite, litPicture)) return core::failed("the sprite " + std::to_string(i) + " is written in the unlit order of the panel files and not in the lit one");
        out.litSheet = internLitSheet(art.sheets, known, sprite.texture, out.sheet, litPicture);
      }
      break;
    }
  }
  return core::done();
}

}  // namespace

// RR2 project: a mod course's own map in the course map's sprites (the sheets read from the map's memory): its road's line, white over a dark shadow, fitted into each sprite's
// rectangle (a margin of 4 pixels), and the markers' row made to match (`HudMapMarkerRow`: the car's simulation x and z, the nodes' units, over the scale, from the row's
// origin). The style is a choice (white 3 pixels wide, the shadow 2 pixels down and right).
static void drawModCourseMap(const ModCourse& mod, const KnownSheets& known, HudArt& art, const CoursePack* original) {
  const auto pack = parseCoursePack(modCoursePackFor(mod, 0), 0);
  if (!pack.ok() || pack.value.nodes.size() < 3) return;
  std::vector<std::pair<float, float>> road;
  float x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f;
  for (const auto& node : pack.value.nodes) {
    road.emplace_back(node.point[0], node.point[2]);
    x0 = std::min(x0, node.point[0]); x1 = std::max(x1, node.point[0]);
    z0 = std::min(z0, node.point[2]); z1 = std::max(z1, node.point[2]);
  }
  std::set<std::int32_t> mapSheets;
  for (const auto& [key, sheet] : known) if (key.first == Memory::Map) mapSheets.insert(sheet);
  bool rowSet = false;
  for (const HudArtSprite& sprite : art.sprites) {
    if (sprite.sheet < 0 || !mapSheets.count(sprite.sheet) || sprite.width < 16 || sprite.height < 16) continue;
    HudSheet& sheet = art.sheets[static_cast<std::size_t>(sprite.sheet)];
    const float margin = 4.0f;
    const float w = static_cast<float>(sprite.width) - 2 * margin, h = static_cast<float>(sprite.height) - 2 * margin;
    const float scale = std::max((x1 - x0) / w, (z1 - z0) / h);
    if (!(scale > 0.0f)) continue;
    const float mx = margin + (w - (x1 - x0) / scale) / 2, my = margin + (h - (z1 - z0) / scale) / 2;
    const auto px = [&](float x) { return (x - x0) / scale + mx; };
    const auto py = [&](float z) { return (z1 - z) / scale + my; };
    // Where the sprite's pixels land on the screen (in the marker row's pixels): the original map's road, placed by the original row from the RR5 course's nodes, against where its picture
    // has pixels (the top-left corners matched: the picture's shadow falls down and right) [inferido: the screen place of a map sprite is its call's, which the art does not hold]
    std::int32_t offX = sprite.x, offY = sprite.y;
    if (original != nullptr && !original->nodes.empty()) {
      std::int32_t ox0 = sprite.width, oy0 = sprite.height;
      for (std::int32_t y = 0; y < sprite.height; ++y)
        for (std::int32_t x = 0; x < sprite.width; ++x) {
          const std::size_t at = (static_cast<std::size_t>(sprite.v + y) * sheet.width + static_cast<std::size_t>(sprite.u + x)) * 4;
          if (at + 3 < sheet.rgba.size() && sheet.rgba[at + 3] > 0) { ox0 = std::min(ox0, x); oy0 = std::min(oy0, y); }
        }
      float sx0 = 1e30f, sy0 = 1e30f;
      for (const auto& node : original->nodes) {
        sx0 = std::min(sx0, static_cast<float>(art.mapMarkers.dx) + node.point[0] / art.mapMarkers.scale);
        sy0 = std::min(sy0, static_cast<float>(art.mapMarkers.dy) - node.point[2] / art.mapMarkers.scale);
      }
      if (ox0 < sprite.width) {
        offX = static_cast<std::int32_t>(std::lround(sx0)) - ox0 - 1;   // (the road's centre runs a pixel or so inside the picture's edge)
        offY = static_cast<std::int32_t>(std::lround(sy0)) - oy0 - 1;
        std::printf("mods: course map sprite at (%d, %d) on the screen (the art's %d, %d)\n", offX, offY, sprite.x, sprite.y);
      }
    }
    // clear the sprite's rectangle, then stamp the shadow and the line
    for (std::int32_t y = 0; y < sprite.height; ++y)
      for (std::int32_t x = 0; x < sprite.width; ++x) {
        const std::size_t at = (static_cast<std::size_t>(sprite.v + y) * sheet.width + static_cast<std::size_t>(sprite.u + x)) * 4;
        if (at + 3 < sheet.rgba.size()) sheet.rgba[at + 3] = 0;
      }
    const auto stamp = [&](float cx, float cy, float radius, std::uint8_t grey, std::uint8_t alpha) {
      for (std::int32_t y = static_cast<std::int32_t>(cy - radius - 1); y <= static_cast<std::int32_t>(cy + radius + 1); ++y)
        for (std::int32_t x = static_cast<std::int32_t>(cx - radius - 1); x <= static_cast<std::int32_t>(cx + radius + 1); ++x) {
          if (x < 0 || y < 0 || x >= sprite.width || y >= sprite.height) continue;
          const float d = std::hypot(static_cast<float>(x) + 0.5f - cx, static_cast<float>(y) + 0.5f - cy);
          if (d > radius) continue;
          const std::size_t at = (static_cast<std::size_t>(sprite.v + y) * sheet.width + static_cast<std::size_t>(sprite.u + x)) * 4;
          if (at + 3 >= sheet.rgba.size()) continue;
          sheet.rgba[at] = sheet.rgba[at + 1] = sheet.rgba[at + 2] = grey;
          sheet.rgba[at + 3] = std::max(sheet.rgba[at + 3], alpha);
        }
    };
    for (int layer = 0; layer < 2; ++layer) {
      const float off = layer == 0 ? 2.0f : 0.0f;
      for (std::size_t i = 0; i < road.size(); ++i) {
        const auto& a = road[i];
        const auto& b = road[(i + 1) % road.size()];
        const float ax = px(a.first) + off, ay = py(a.second) + off, bx = px(b.first) + off, by = py(b.second) + off;
        const int steps = std::max(1, static_cast<int>(std::hypot(bx - ax, by - ay) * 2));
        for (int k = 0; k <= steps; ++k) {
          const float t = static_cast<float>(k) / static_cast<float>(steps);
          if (layer == 0) stamp(ax + (bx - ax) * t, ay + (by - ay) * t, 1.8f, 40, 200);
          else stamp(ax + (bx - ax) * t, ay + (by - ay) * t, 1.5f, 255, 255);
        }
      }
    }
    if (!rowSet) {
      art.mapMarkers.scale = scale;
      art.mapMarkers.dx = offX + static_cast<std::int32_t>(mx - x0 / scale);
      art.mapMarkers.dy = offY + static_cast<std::int32_t>(my + z1 / scale);
      rowSet = true;
    }
  }
}

core::Outcome<HudArt> buildHudArt(GameFiles& game, const ExecutableImage& image, std::int32_t kind, std::uint32_t mapIndex, std::uint32_t rankEntry) {
  using Result = core::Outcome<HudArt>;
  const HudRelease& release = game.release().hud;
  const auto files = hudFilesOfKind(image, release, kind);
  if (!files.ok()) return Result::failure(files.error);

  HudArt art;
  art.kind = kind;
  const auto table = readHudSprites(image, release);
  if (!table.ok()) return Result::failure(table.error);

  if (const core::Status needle = readNeedle(game, image, release, files.value, art); !needle.ok()) return Result::failure(needle.error);   // (the two-player kind has none: its readout is sprites)
  const auto bands = readHudRevBands(image, release);
  if (!bands.ok()) return Result::failure(bands.error);
  art.revBands = bands.value;
  const auto markers = readHudMapMarkerRow(image, release, mapIndex);
  if (!markers.ok()) return Result::failure(markers.error);
  art.mapMarkers = markers.value;

  const auto commonPack = game.archive().readUnpacked(release.commonEntry);
  if (!commonPack.ok()) return Result::failure("the common file: " + commonPack.error);
  auto meshFont = readHudMeshFont(commonPack.value, image, release);
  if (!meshFont.ok()) return Result::failure("the mesh text: " + meshFont.error);
  art.meshFont = std::move(meshFont.value);
  auto message = readHudMessage(image, release);
  if (!message.ok()) return Result::failure(message.error);
  art.message = std::move(message.value);
  auto countdown = readHudCountdown(image, release);
  if (!countdown.ok()) return Result::failure(countdown.error);
  art.countdown = std::move(countdown.value);
  auto fade = readHudFadeTable(image, release);
  if (!fade.ok()) return Result::failure(fade.error);
  art.fade = fade.value;
  auto colours = readMenuColours(game.archive(), game.release().menu);   // (the table the menus read: `0x257E28` loads it for both)
  if (!colours.ok()) return Result::failure("the HUD's colour table: " + colours.error);
  if (colours.value.words.size() != kHudColourWords) return Result::failure("the HUD's colour table holds " + std::to_string(colours.value.words.size()) + " words, not " + std::to_string(kHudColourWords));
  art.colours = std::move(colours.value.words);

  Memories memories;
  if (const core::Status s = composeKindFiles(game, release, files.value, memories); !s.ok()) return Result::failure(s.error);

  for (gs::ImageMemory* memory : {&memories.textSection, &memories.textSectionOnes}) {
    if (const core::Status s = composeHudCommonSection(game.archive(), release, release.commonTextSection, *memory); !s.ok()) return Result::failure(s.error);
  }

  for (gs::ImageMemory* map : {&memories.map, &memories.mapOnes}) {
    if (const core::Status s = composeHudMapSheet(game.archive(), release, mapIndex, *map); !s.ok()) return Result::failure(s.error);
  }

  for (gs::ImageMemory* memory : {&memories.signPanel, &memories.signPanelOnes}) {
    if (const core::Status s = composeHudCommonSection(game.archive(), release, release.commonSignPanelSection, *memory); !s.ok()) return Result::failure(s.error);
  }

  KnownSheets known;   // (the memory, the register) pairs already read: one picture each
  if (const core::Status fonts = readFonts(game, image, release, kind, memories, art, known); !fonts.ok()) return Result::failure(fonts.error);
  if (const core::Status sign = readHudSign(image, release, art, rankEntry); !sign.ok()) return Result::failure(sign.error);
  if (const core::Status panel = readHudSignPanelArt(memories, image, release, art, known); !panel.ok()) return Result::failure(panel.error);
  if (const core::Status cut = cutSprites(table.value, release, memories, art, known); !cut.ok()) return Result::failure(cut.error);
  if (const ModCourse* mod = activeModCourse()) {
    std::optional<CoursePack> original;
    if (const auto file = game.archive().readUnpacked(game.release().entries.coursePackFirst + mapIndex); file.ok()) {
      if (auto parsed = parseCoursePack(file.value, mapIndex); parsed.ok()) original = std::move(parsed.value);
    }
    drawModCourseMap(*mod, known, art, original ? &*original : nullptr);
  }
  return Result::success(std::move(art));
}

}  // namespace kamata::assets
