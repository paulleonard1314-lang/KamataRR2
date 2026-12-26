#include "ui/menu/screens/race_mode_list/race_mode_list.h"

#include <algorithm>
#include <array>
#include <vector>

#include "assets/free_race.h"
#include "assets/team_career.h"
#include "career/rules/mode_gate.h"
#include "online/room.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/free_race/free_race.h"
#include "ui/menu/screens/mode_carousel/mode_carousel.h"
#include "ui/menu/screens/online/online.h"
#include "ui/menu/screens/team_career/team_career.h"

namespace kamata::ui::menu {

namespace u1b = kit::ext::u1b;

namespace {

// ---- Sites ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// 0x275678 (the trace's `ra`; the ones marked were read from the disassembly, jal address plus 8).
constexpr Site kHintSet = 0x275750;
constexpr Site kModeSound = 0x275758;         // 0x2A0898 without arguments
constexpr Site kListNav = 0x2757BC;
constexpr Site kGateCueA = 0x275890, kGateCueB = 0x2758A0;   // group 0 shut (disassembly)
constexpr Site kGateCueC = 0x2758F4, kGateCueD = 0x275904;   // group 1 shut (disassembly)
constexpr Site kEnterCarouselFromExit = 0x275958;            // (disassembly)
constexpr Site kExitCue = 0x275968;                          // (disassembly)
constexpr Site kFadeOut = 0x275988;
constexpr Site kEnterRunner = 0x2759B8;
constexpr Site kSelectSound = 0x2759E0;
constexpr Site kSelectCue = 0x2759F8;
constexpr Site kListCancel = 0x275A28;                       // (disassembly)
constexpr Site kEnterCarouselFromCancel = 0x275A74;          // (disassembly)

// 0x2750B0.
constexpr Site kArrowLeft = 0x27530C, kArrowRight = 0x275324;
constexpr Site kTitleWidth = 0x2753DC, kTitleColour = 0x2753F4, kTitleText = 0x27540C;
constexpr Site kRuleColourA = 0x275414, kRuleColourB = 0x275420, kRuleLine = 0x275444;
constexpr Site kNameWidth = 0x27547C, kNameColour = 0x275494, kNameText = 0x2754AC;
constexpr Site kLineAWidth = 0x2754E4, kLineAColour = 0x2754FC, kLineAText = 0x275514;
constexpr Site kLineBWidth = 0x27554C, kLineBColour = 0x275564, kLineBText = 0x27557C;
constexpr Site kPacketKick = 0x2755A0;                       // stores, not a call (assumed address)
constexpr Site kPictureSprite = 0x2755D4;
constexpr Site kPicture = 0x275604;                          // 0x274428, a scene request
constexpr Site kPictureSwizzle = 0x275628;                   // 0x274528, only for the exit row

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitleFormat = 0x32D420;             // "SELECT RACE MODE"
constexpr std::uint32_t kQuotedFormat = 0x3340A8;
constexpr std::uint32_t kNameTable = 0x32D080;               // 8 entries of 16 bytes: EXIT, then the seven modes
constexpr std::uint32_t kLineATable = 0x32D100;              // 8 entries of 56 bytes
constexpr std::uint32_t kLineBTable = 0x32D2C0;              // 8 entries of 44 bytes
constexpr int kModes = 7;
constexpr int kNavDelay = 0x14;
constexpr std::uint32_t kCounterLimit = 0x77;
constexpr std::uint32_t kExitItem = 0x20;
constexpr std::int32_t kShutTimer = -0xD2;                   // the notice's display time
constexpr std::uint32_t kSubModeFadeIn = 0, kSubModeWait = 1, kSubModeLeaving = 2;
constexpr std::size_t kWord54 = blockIndex(0x1E30854);       // "the select cue was made"
constexpr std::size_t kWord58 = blockIndex(0x1E30858);       // cleared every tick (a tick counter of the loader's)

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }

// Our own rows: after the Grand Prix, the team career (RR2 project, assets/team_career.h) when its courses are installed, and the online races (src/online) when the run has a network; after the Time Attack, the free race
// (RR2 project, assets/free_race.h). The game's own rules keep reading the list without them.
struct OwnRow {
  int after;               // the mode whose row it follows
  bool (*listed)();
  int screen;
  const char* name;
  const char* lineA;
  const char* lineB;
  const char* text;        // the information line's
  std::size_t textSlot;    // of assets::team::setText
  int picture;             // the mode whose picture it borrows without an emblem of its own
  std::int32_t (*emblem)();   // its emblem's sprite, or -1
};
constexpr int kGrandPrixMode = 0, kTimeAttackMode = 2;
constexpr std::array<OwnRow, 3> kOwnRows = {{
    {kGrandPrixMode, [] { return !assets::team::championships().empty(); }, kTeamCareerScreen, "TEAM CAREER", "Build a team of your own,", "from the first car to the city's title.",
     "Found a team, buy its cars, sign its sponsors and race for the championships.", 0xD0, 0, assets::team::emblemSprite},
    {kGrandPrixMode, [] { return online::room().usable(); }, kOnlineScreen, "ONLINE", "Race a friend over the internet,", "against each other or as one team.",
     "Make a room and give its code to a friend, or type the code of a friend's room.", 0xD1, 1, [] { return -1; }},
    {kTimeAttackMode, [] { return true; }, kFreeRaceScreen, "FREE RACE", "Race against as many rivals as you like,", "on the course and for the laps you choose.",
     "Choose the course, the laps, the rivals and how they drive, and race them.", 0xD2, 4, assets::free_race::emblemSprite},
}};
constexpr std::int32_t kOwnCue = 2;   // the menus' decision: no voice of the game's names them

// The list, row by row: one of ours, or the game's (its row in the list without ours). The last row is the exit.
struct Row {
  const OwnRow* own = nullptr;
  int game = 0;
};
std::vector<Row> rowsOf(const career::Record& record) {
  std::vector<Row> rows;
  int game = 0;
  for (int mode = 0; mode < kModes; ++mode) {
    if (record.mode_unlocked[static_cast<std::size_t>(mode)] != 0) rows.push_back({nullptr, game++});
    for (const OwnRow& own : kOwnRows)
      if (own.after == mode && own.listed()) rows.push_back({&own, 0});
  }
  rows.push_back({nullptr, game});
  return rows;
}
Row rowAt(const career::Record& record, int row) {
  const std::vector<Row> rows = rowsOf(record);
  return rows[static_cast<std::size_t>(std::clamp(row, 0, static_cast<int>(rows.size()) - 1))];
}
std::uint32_t itemOf(const OwnRow& own) { return static_cast<std::uint32_t>(own.screen) + 0xD; }   // the item the list enters a runner by

// 0x2750B0: the unlocked modes in order (the row's mode), the title, the mode's name and two lines, the picture, the backdrop.
void drawModeList(MenuKit& kit) {
  const career::Record& record = kit.record();
  std::array<int, 8> modes;
  modes.fill(-1);
  int found = 0;
  for (int i = 0; i < kModes; ++i)
    if (record.mode_unlocked[static_cast<std::size_t>(i)] != 0) modes[static_cast<std::size_t>(found++)] = i;
  const Row at = rowAt(record, asInt(kit.word(word::kSelH)));
  const OwnRow* own = at.own;
  const int entry = own != nullptr ? own->picture : modes[asWord(at.game) & 7];   // -1: the exit row

  arrow(kit, kArrowLeft, 0x56, 0xC2, 0x1C, 2, 0x80000000u);
  arrow(kit, kArrowRight, 0x237, 0xC2, 0x1C, 3, 0x80000000u);
  std::uint32_t& counter = kit.word(word::kCounter);
  counter += counter != kCounterLimit ? 1u : 0u;

  const auto line = [&](int font, int y, std::uint32_t ref, Site widthSite, Site colourSite, Site textSite) {
    const int width = kit.textWidth(widthSite, font, ref);
    kit.text(textSite, font, 0x140 - width / 2, y, ref, kit.colour(colourSite, 0xFB));
  };
  using Arg = u1b::FormatArg;
  view::MenuCallFrame& frame = kit.context().frame;
  line(1, 0x56, exeText(kTitleFormat), kTitleWidth, kTitleColour, kTitleText);
  const std::uint32_t rule0 = kit.colour(kRuleColourA, 0xF3);
  const std::uint32_t rule1 = kit.colour(kRuleColourB, 0xF3);
  gradientLine(kit, kRuleLine, 0x80, 0x67, 0x200, 0x67, rule0, rule1, 0xFFFFFF);

  const std::uint32_t slot = static_cast<std::uint32_t>(entry + 1);   // entry -1 reads the first table entry
  const std::uint32_t name = own != nullptr ? runtimeText(frame, own->name) : exeText(kNameTable + slot * 16);
  line(7, 0x120, u1b::bufferText(frame, kQuotedFormat, {Arg::text(name)}), kNameWidth, kNameColour, kNameText);
  line(5, 0x134, own != nullptr ? runtimeText(frame, own->lineA) : exeText(kLineATable + slot * 56), kLineAWidth, kLineAColour, kLineAText);
  line(5, 0x142, own != nullptr ? runtimeText(frame, own->lineB) : exeText(kLineBTable + slot * 44), kLineBWidth, kLineBColour, kLineBText);

  if (const std::int32_t emblem = own != nullptr ? own->emblem() : -1; emblem >= 0) {   // RR2 project: our row's emblem, still, on the pictures' white band
    constexpr int kBandY = 0x70, kBandWidth = 0x280, kBandHeight = 0xA0, kEmblemX = 0xCC, kEmblemY = 0x76;
    kit.sprite(kit::ext::runner::kSiteAddition, emblem, kEmblemX, kEmblemY, 0xFFFFFF, 1, 0x80808080u);
    kit.fill(kit::ext::runner::kSiteAddition, kRectangleBlock, 0, kBandY, kBandWidth, kBandHeight, 0x80E4E4E4u, 0xFFFFFF, 1);
    u1b::menuBackdrop(kit);
    return;
  }
  kit.directPacket(kPacketKick, 2, {0xE, 1, 0x3F, 0});
  kit.sprite(kPictureSprite, 0x2A, 0, 0x70, 0xFFFFFF, 1, 0x80808080u);
  // 0x220100 (a wait on the GPU) is not modelled; 0x274428 decodes picture set entry + 7 (the exit row's is set 6), frame counter / 2.
  u1b::pictureRequest(kit, u1b::kScenePicture, kPicture, static_cast<std::uint32_t>(entry + 7), counter / 2);
  if (entry == -1) u1b::pictureRequest(kit, u1b::kScenePictureSwizzle, kPictureSwizzle, 0, 0);
  u1b::menuBackdrop(kit);
}

}  // namespace

MenuResult stepRaceModeList(MenuKit& kit, std::size_t row) {
  (void)row;   // the screen keeps no state of its own: its words are the block's
  assets::free_race::end();   // whatever led out of it
  const career::Record& record = kit.record();
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& selection = kit.word(word::kSelH);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& timer = kit.word(word::kTimer18);
  std::uint32_t& textId = kit.word(word::kTextId);
  std::uint32_t& flag = kit.word(word::kFlag);
  const int count = static_cast<int>(rowsOf(record).size());

  hintSet(kit, kHintSet, 1);
  kit.sound(kModeSound, SoundFn::Fn2A0898, {});
  kit.word(kWord58) = 0;
  if (subMode == kSubModeFadeIn && counter == static_cast<std::uint32_t>(kNavDelay)) subMode = kSubModeWait;
  if (subMode == kSubModeWait && asInt(counter) >= kNavDelay && kit.listNav(kListNav, count, 1, 0, 0)) {
    timer = 0;
    flag = 0;
    counter = 0;
  }
  timer += 1;
  const Row at = rowAt(record, asInt(selection));
  const OwnRow* own = at.own;
  if (asInt(timer) > 0) textId = own != nullptr ? assets::team::setText(own->textSlot, own->text) : career::mode_list_item(record, at.game);

  const bool confirmed = subMode == kSubModeLeaving || (subMode == kSubModeWait && kit.pads().pad[0].decision != 0);
  if (confirmed) {
    const career::ModeGateResult gate = career::mode_list_gate(record, textId);
    if (gate.gate != career::ModeGate::Open) {
      const bool first = gate.gate == career::ModeGate::ShutByGroup0;
      kit.sound(first ? kGateCueA : kGateCueC, SoundFn::Cue, {0x235, 0xFFFF, 3});
      kit.sound(first ? kGateCueB : kGateCueD, SoundFn::Cue, {2, 0xFFFF, 3});
      timer = static_cast<std::uint32_t>(kShutTimer);
      textId = gate.item;
      drawModeList(kit);
    } else if (selection == static_cast<std::uint32_t>(count - 1)) {
      drawModeList(kit);
      kit.word(word::kSelHPrev) = 7;
      kit.enterScreen(kEnterCarouselFromExit, 0x15, 3, 1);
      kit.sound(kExitCue, SoundFn::Cue, {2, 0xFFFF, 3});
      flag = 1;
      textId = kExitItem;
      subMode = kSubModeWait;
    } else if (kit.fadeOutStep(kFadeOut)) {
      drawModeList(kit);
      flag = 0;
      subMode = kSubModeFadeIn;
      kit.word(kWord54) = 0;
      kit.enterScreen(kEnterRunner, asInt(own != nullptr ? itemOf(*own) : textId) - 0xD, 5, 1);
    } else {
      drawModeList(kit);
      if (kit.word(kWord54) == 0) {
        kit.word(kWord54) = 1;
        kit.sound(kSelectSound, SoundFn::Fn2A0898, {});
        kit.sound(kSelectCue, SoundFn::Cue, {own != nullptr ? kOwnCue : asInt(textId) * 2 + 0x1D6, 0xFFFF, 3});
      }
      subMode = kSubModeLeaving;
    }
  } else {
    kit.word(kWord54) = 0;
    drawModeList(kit);
  }

  if (subMode == kSubModeWait && kit.listCancel(kListCancel, 0) != 0) {
    if (selection == static_cast<std::uint32_t>(count - 1)) {
      kit.word(word::kSelHPrev) = 7;
      kit.enterScreen(kEnterCarouselFromCancel, 0x15, 3, 1);
      textId = kExitItem;
      subMode = kSubModeWait;
    } else {
      kit.word(word::kSelHPrev) = selection;
      timer = 0;
      selection = static_cast<std::uint32_t>(count - 1);
    }
    flag = 1;
    counter = 0;
  }
  return MenuResult{};
}

std::uint32_t raceModeListRow(const career::Record& record, std::uint32_t gameRow) {
  const std::vector<Row> rows = rowsOf(record);
  for (std::size_t k = 0; k < rows.size(); ++k)
    if (rows[k].own == nullptr && asWord(rows[k].game) == gameRow) return static_cast<std::uint32_t>(k);
  return 0;
}
std::uint32_t raceModeListRowOfScreen(const career::Record& record, int screen) {
  const std::vector<Row> rows = rowsOf(record);
  for (std::size_t k = 0; k < rows.size(); ++k)
    if (rows[k].own != nullptr && rows[k].own->screen == screen) return static_cast<std::uint32_t>(k);
  return 0;
}

MenuResult tailRaceModeList(MenuKit& kit) { return stepRaceModeList(kit, static_cast<std::size_t>(findScreenByName("race_mode_list"))); }

}  // namespace kamata::ui::menu
