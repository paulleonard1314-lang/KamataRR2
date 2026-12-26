#include "ui/menu/screens/select_class_round/select_class_round_parts.h"

#include <algorithm>
#include <cstring>
#include <vector>

#include "assets/rr2_tours.h"

namespace kamata::ui::menu::class_round {

// ---- 0x262558, cases 2 and 3 for EXTRA: the four rounds that scroll (RR2 project: STANDARD's scroll the same when it has tours) ------------------------------------------------------------------------------------------------------------------------------------------------
// The EXTRA row shows the name of the chosen round (the table of the class names by difficulty, five a difficulty: the row's round is the entry after the class's own) with an arrow each side, and the two rounds
// either side of it above and below; Down and Up (the repeat word) move the round, the lines slide by `cursorBack` and `timer24`. A round past the progress shows a lock and a notice instead of the arrows.

namespace {

// The rows of the scroll (RR2 project): the Grand Prix of the class, the four of EXTRA or STANDARD's one, then the RR2 tours for the class's cars (assets/rr2_tours.h).
constexpr int kExtraGrandPrix = 4;
struct Rows {
  bool extra = true;
  int grandPrix = kExtraGrandPrix;
  std::vector<std::size_t> tours;

  int count() const { return grandPrix + static_cast<int>(tours.size()); }
  bool isTour(int row) const { return row >= grandPrix; }
  std::size_t tourOf(int row) const { return tours[static_cast<std::size_t>(row - grandPrix)]; }
};
Rows rowsOf(bool extra) { return {extra, extra ? kExtraGrandPrix : 1, assets::rr2ToursFor(extra)}; }

// Whether the class's Grand Prix scroll: EXTRA's always, STANDARD's one when it has tours after it.
bool scrolls(std::uint32_t selV) { return selV == 1 || (selV == 0 && !assets::rr2ToursFor(false).empty()); }

// The name of the row (the difficulty's row of names holds the class's own name, STANDARD's Grand Prix, then the four rounds of EXTRA), and the word after it (" GP"; a tour has none).
std::uint32_t extraName(MenuKit& kit, const Rows& rows, int row) {
  if (rows.isTour(row)) return runtimeText(kit.context().frame, assets::rr2Tours()[rows.tourOf(row)].name);
  return pointedText(kit, kFmtPlain, kCaptionBasis + asWord(kit.record().difficulty * 5 + row + (rows.extra ? 1 : 0)) * 4);
}
std::uint32_t extraWord(const Rows& rows, int row) { return exeText(rows.isTour(row) ? kExeTextEmpty : kFmtWord); }

// Whether the row is not open yet: past the career's progress, or a tour whose turn has not come.
bool extraLocked(const career::Record& record, const Rows& rows, int row) { return rows.isTour(row) ? !assets::rr2TourOpen(rows.tourOf(row)) : rows.extra && record.gp_progress < row + 1; }

// The picture beside the chosen row: the round's own, a tour's by its grade; -1: none (STANDARD's Grand Prix).
int extraPicture(const Rows& rows, int row) {
  if (rows.isTour(row)) return 0xDB + assets::rr2Tours()[rows.tourOf(row)].grade;
  return rows.extra ? 0xDB + row : -1;
}
// A tour's name may be wider than any Grand Prix's: its picture then stands further left, clear of it.
void extraSprite(MenuKit& kit, const Rows& rows, int row, int nameWidth, Site sprite, Site colour) {
  constexpr int kPlace = 0xB4, kNameMiddle = 300, kPictureRoom = 0x1C;
  const int x = rows.isTour(row) ? std::min(kPlace, kNameMiddle - nameWidth / 2 - kPictureRoom) : kPlace;
  if (const int picture = extraPicture(rows, row); picture >= 0) kit.sprite(sprite, picture, x, 0xB7, 0xFFFFFF, 1, kit.colour(colour, 0xFB));
}

// Left and Right (RR2 project): the first row of the group before or after: the Grand Prix, then the tours' grades.
int groupStart(const Rows& rows, int row, int step) {
  const auto groupOf = [&](int r) { return rows.isTour(r) ? assets::rr2Tours()[rows.tourOf(r)].grade + 1 : 0; };
  const int count = rows.count();
  int at = row;
  if (step > 0) {
    while (at < count && groupOf(at) == groupOf(row)) ++at;
    return at == count ? 0 : at;
  }
  while (at > 0 && groupOf(at - 1) == groupOf(row)) --at;
  if (at != row) return at;   // from inside a group, its own first row
  at = (row + count - 1) % count;
  while (at > 0 && groupOf(at - 1) == groupOf(at)) --at;
  return at;
}

// Down and Up (the repeat word) move the round: the row that scrolls, the clock that slides the lines and the cue.
void extraInput(MenuKit& kit, const Rows& rows, ClassRound& s, int c) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& timer18 = kit.word(word::kTimer18);
  std::uint32_t& timer24 = kit.word(word::kTimer24);
  if (flag == 2 && c > 0xDB) {
    if ((kit.pads().pad[0].repeat & kPadDown) != 0) {
      s.cursorBack = 1;
      timer24 = 0;
      timer18 = asInt(timer18) >= rows.count() - 1 ? 0 : timer18 + 1;
      s.pending = 0;
      kit.sound(kExtraCueDown, SoundFn::Cue, {0, 0xFFFF, 3});
    }
    if ((kit.pads().pad[0].repeat & kPadUp) != 0) {
      timer24 = 0;
      timer18 = timer18 == 0 ? asWord(rows.count() - 1) : timer18 - 1;
      s.cursorBack = asWord(-1);
      s.pending = 0;
      kit.sound(kExtraCueUp, SoundFn::Cue, {0, 0xFFFF, 3});
    }
    const std::uint32_t sides = kit.pads().pad[0].repeat & (kPadLeft | kPadRight);
    if (!rows.tours.empty() && (sides == kPadLeft || sides == kPadRight)) {
      timer18 = asWord(groupStart(rows, asInt(timer18), sides == kPadRight ? 1 : -1));
      timer24 = 0;
      s.cursorBack = sides == kPadRight ? 1 : asWord(-1);
      s.pending = 0;
      kit.sound(kExtraCueDown, SoundFn::Cue, {0, 0xFFFF, 3});
    }
  }
}

// The chosen round's line: its name and the arrows, with the lock and the notice of a round the progress has not opened. `window` is the 80 ticks in which the line moves.
void extraChosen(MenuKit& kit, const Rows& rows, int c, int slide, bool window) {
  std::uint32_t& timer18 = kit.word(word::kTimer18);
  std::uint32_t& timer24 = kit.word(word::kTimer24);
  const career::Record& record = kit.record();
  const std::uint32_t arrowRef = extraWord(rows, asInt(timer18));
  const std::uint32_t nameRef = extraName(kit, rows, asInt(timer18));
  const int nameWidth = kit.textWidth(kExtraWidth, 2, nameRef);
  if (window) {
    if (extraLocked(record, rows, asInt(timer18))) {   // a round not open yet: the lock, the notice and the round's name fade in over the notice's clock
      kit.colourSave(kExtraLockSave, 3, 0xFB);
      kit.colourFade(kExtraLockFade, 0xFB, toInt(127.0f - kit.gauge(kExtraLockGauge, asInt(timer24), 0x12, 0x20)));
      extraSprite(kit, rows, asInt(timer18), nameWidth, kExtraLockSprite, kExtraLockColour);
      kit.colourRestore(kExtraLockRestore, 3, 0xFB);
      runner::textFaded(kit, kExtraNoticeText, 6, 0x11C, 0xBB, 0xFC, toInt(127.0f - kit.gauge(kExtraNoticeGauge, asInt(timer24), 0x12, 0x7F)), exeText(0x32C258));
      runner::textFaded(kit, kExtraNameTextA, 2, slide - (nameWidth / 2 - 300), 0xB8, 0xFB, toInt(127.0f - kit.gauge(kExtraNameGaugeA, asInt(timer24), 0x12, 0xC)), nameRef);
      runner::textFaded(kit, kExtraArrowText, 2, nameWidth / 2 + 300, 0xB8, 0xFB, toInt(127.0f - kit.gauge(kExtraArrowGauge, asInt(timer24), 0x12, 0xC)), arrowRef);
    } else {
      kit.colourSave(kExtraOpenSave, 3, 0xFB);
      kit.colourFade(kExtraOpenFade, 0xFB, toInt(127.0f - kit.gauge(kExtraOpenGauge, asInt(timer24), 0x12, 0x7F)));
      extraSprite(kit, rows, asInt(timer18), nameWidth, kExtraOpenSprite, kExtraOpenColour);
      kit.colourRestore(kExtraOpenRestore, 3, 0xFB);
      runner::textFaded(kit, kExtraNameTextB, 2, slide - (nameWidth / 2 - 300), 0xB8, 0xFB, toInt(127.0f - kit.gauge(kExtraNameGaugeB, asInt(timer24), 0x12, 0x7F)), nameRef);
      runner::textFaded(kit, kExtraArrowText, 2, nameWidth / 2 + 300, 0xB8, 0xFB, toInt(127.0f - kit.gauge(kExtraArrowGauge, asInt(timer24), 0x12, 0x7F)), arrowRef);
    }
  } else {
    kit.colourSave(kExtraEaseSave, 3, 0xFB);
    kit.colourFade(kExtraEaseFade, 0xFB, toInt(127.0f - kit.gaugeEased(kExtraEaseGauge, c - 0xA0, 0x3C, 0x8C, 200, 0x7F)));
    extraSprite(kit, rows, asInt(timer18), nameWidth, kExtraEaseSprite, kExtraEaseColour);
    kit.colourRestore(kExtraEaseRestore, 3, 0xFB);
    runner::textFaded(kit, kExtraEaseNameText, 2, slide - (nameWidth / 2 - 300), 0xB8, 0xFB, toInt(127.0f - kit.gauge(kExtraEaseNameGauge, c - 0xA0, 0x3C, 0x7F)), nameRef);
    runner::textFaded(kit, kExtraEaseArrowText, 2, nameWidth / 2 + 300, 0xB8, 0xFB, toInt(127.0f - kit.gaugeEased(kExtraEaseArrowGauge, c - 0xA0, 0x3C, 0x8C, 200, 0x7F)), arrowRef);
  }
}

// The three rows below the chosen one (the names of the next rounds, with the arrows' text beside them), then, in the window, the row that scrolls in or out. `cursorBack` is the last move's direction.
void extraBelow(MenuKit& kit, const Rows& rows, const ClassRound& s, int c, bool window) {
  std::uint32_t& timer18 = kit.word(word::kTimer18);
  std::uint32_t& timer24 = kit.word(word::kTimer24);
  const int count = rows.count();
  float shift = 0.0f;
  int rowY = 0xDE;
  for (int row = 1; row < 4; ++row) {
    const int move = asInt(s.cursorBack) * -0x14;
    shift = static_cast<float>(toInt(kit.gauge(kExtraRowGauge, asInt(timer24), 0x12, move))) - static_cast<float>(move);
    const int listed = (row + asInt(timer18)) % count;
    const std::uint32_t rowRef = extraName(kit, rows, listed), arrowRef = extraWord(rows, listed);
    const int half = kit.textWidth(kExtraRowWidth, 2, rowRef) / 2;
    const int y1 = toInt(static_cast<float>(rowY) + shift), y2 = toInt(static_cast<float>(rowY + 2) + shift);
    const bool slidIn = window && ((row == 1 && asInt(s.cursorBack) == -1) || (row == 3 && asInt(s.cursorBack) == 1));
    const auto fade = [&](int k) {   // the alpha of the k-th text: the notice's clock while the row slides in, else the page's ease
      return slidIn ? toInt(127.0f - kit.gauge(kExtraRowGaugeA[k], asInt(timer24), 0x12, 0x7F)) : toInt(127.0f - kit.gaugeEased(kExtraRowEase[k], c - 0xA0, 0x3C, 0x8C, 200, 0x7F));
    };
    const auto at = [&](int k) { return slidIn ? kExtraRowTextA[k] : kExtraRowTextB[k]; };
    runner::textFaded(kit, at(0), 2, 300 - half, y1, 0xFB, fade(0), rowRef);
    runner::textFaded(kit, at(1), 2, 0x12E - half, y2, 0xF6, fade(1), rowRef);
    runner::textFaded(kit, at(2), 2, half + 300, y1, 0xFB, fade(2), arrowRef);
    runner::textFaded(kit, at(3), 2, half + 0x12E, y2, 0xF6, fade(3), arrowRef);
    rowY += 0x14;
  }
  if (window) {
    const int edge = asInt(s.cursorBack) != -1 ? 0 : 4;
    const int listed = (edge + asInt(timer18)) % count;
    const std::uint32_t endRef = extraName(kit, rows, listed), arrowRef = extraWord(rows, listed);
    const int half = kit.textWidth(kExtraEndWidth, 2, endRef) / 2;
    const int base = (edge - 1) * 0x14;
    const int y1 = toInt(static_cast<float>(base + 0xDE) + shift), y2 = toInt(static_cast<float>(base + 0xE0) + shift);
    runner::textFaded(kit, kExtraEndText[0], 2, 300 - half, y1, 0xFB, toInt(kit.gauge(kExtraEndGauge[0], asInt(timer24), 0x12, 0x7F)), endRef);
    runner::textFaded(kit, kExtraEndText[1], 2, 0x12E - half, y2, 0xF6, toInt(kit.gauge(kExtraEndGauge[1], asInt(timer24), 0x12, 0x7F)), endRef);
    runner::textFaded(kit, kExtraEndText[2], 2, half + 300, y1, 0xFB, toInt(kit.gauge(kExtraEndGauge[2], asInt(timer24), 0x12, 0x7F)), arrowRef);
    runner::textFaded(kit, kExtraEndText[3], 2, half + 0x12E, y2, 0xF6, toInt(kit.gauge(kExtraEndGauge[3], asInt(timer24), 0x12, 0x7F)), arrowRef);
  }
}

void extraRows(MenuKit& kit, ClassRound& s, int c, int slide) {
  const Rows rows = rowsOf(kit.word(word::kSelV) == 1);
  extraInput(kit, rows, s, c);
  const bool window = static_cast<std::uint32_t>(c - 0xDC) < 0x50u;
  extraChosen(kit, rows, c, slide, window);
  extraBelow(kit, rows, s, c, window);
}

// The title of the chosen class (the row of the list's names), its two arrows and the note below (STANDARD and MAXIMUM: the EXTRA row draws its rounds instead).
void classTitle(MenuKit& kit, int c, int slide, std::uint32_t selV, int difficulty) {
  const std::uint32_t titleRef = pointedText(kit, kFmtPlain, kCaptionBasis + asWord(difficulty * 5 + (selV == 2 ? 5 : 0)) * 4);
  const int titleWidth = kit.textWidth(kTitleWidth, 2, titleRef);
  runner::textFaded(kit, kTitleLeft, 2, slide - (titleWidth / 2 - 300), 0xB8, 0xFB, toInt(127.0f - kit.gauge(kTitleGauge, c - 0xA0, 0x3C, 0x7F)), titleRef);
  const std::uint32_t wordRef = exeText(kFmtWord);
  runner::textFaded(kit, kTitleRight, 2, slide + titleWidth / 2 + 300, 0xB8, 0xFB, easeAlpha(kit, kTitleEase, c), wordRef);
  const std::uint32_t noteRef = exeText(kFmtNote);
  const int noteWidth = kit.textWidth(kNoteWidth, 5, noteRef);
  runner::textFaded(kit, kNoteA, 5, -(noteWidth / 2) + 0x140, 0xD7, 0xF3, easeAlpha(kit, kNoteEaseA, c), noteRef);
  runner::textFaded(kit, kNoteB, 5, -(noteWidth / 2) + 0x142, 0xD9, 0xF6, easeAlpha(kit, kNoteEaseB, c), noteRef);
  kit.colourSave(kBoxSaveA, 0, 0xF3);
  kit.colourSave(kBoxSaveB, 1, 0xF6);
  kit.colourFade(kBoxFadeA, 0xF3, easeAlpha(kit, kBoxEaseA, c));
  kit.colourFade(kBoxFadeB, 0xF6, easeAlpha(kit, kBoxEaseB, c));
  runner::arrowBoxes(kit);
  kit.colourRestore(kBoxRestoreA, 0, 0xF3);
  kit.colourRestore(kBoxRestoreB, 1, 0xF6);
}

// ---- 0x262558, cases 2 and 3: the round list -------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The round list's hint and text id, the decision (the refusal of a round past the progress, the shuffle of the courses), the cancel, and the clocks.
void roundListInput(MenuKit& kit, ClassRound& s) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& timer18 = kit.word(word::kTimer18);
  std::uint32_t& timer24 = kit.word(word::kTimer24);
  const career::Record& record = kit.record();
  const int difficulty = record.difficulty;
  const bool scroll = scrolls(selV);
  const Rows rows = scroll ? rowsOf(selV == 1) : Rows{};
  const int row = asInt(timer18);
  if (scroll) {   // EXTRA: the four rounds, a set of one text id per round the first tick after each move
    hintSet(kit, kHintExtra, 2);
    if (s.pending++ == 0) kit.word(word::kTextId) = rows.isTour(row) ? assets::kRr2TourTextFirst + asWord(static_cast<int>(rows.tourOf(row))) : asWord(difficulty + (rows.extra ? row * 0xB + 0xD : 6));
  } else if (selV == 0) {
    hintSet(kit, kHintStandard, 0xC);
    kit.word(word::kTextId) = asWord(difficulty + 6);
  } else if (selV == 2) {
    hintSet(kit, kHintMaximum, 0xC);
    kit.word(word::kTextId) = 0x32;
  }
  kit.word(word::kPrelude) = kPreludeProfileAndHelp;
  const bool decided = kit.pads().pad[0].decision != 0;
  if (flag == 3 || (asInt(counter) > 0xB4 && decided)) {
    if (scroll && extraLocked(record, rows, row)) {   // a round past the progress: the refusal cue, its text, the notice's own clock
      kit.sound(kCueExtraRefused, SoundFn::Cue, {0x235, 0xFFFF, 3});
      kit.word(word::kTextId) = 5;
      s.pending = asWord(-0x78);
    } else {
      if (flag == 2) {
        counter = 300;
        const bool tour = scroll && rows.isTour(row);
        assets::chooseRr2Tour(tour ? static_cast<std::int32_t>(rows.tourOf(row)) : -1);
        runner::setPrefixHalf(kit, kClassAddress, tour ? assets::kRr2TourMenuClass : selV == 0 ? 0u : (selV == 2 ? 5u : timer18 + 1));
        flag = 3;
        runner::setPrefixHalf(kit, kClassSideAddress, selV != 0 ? 1u : 0u);
      }
      if (counter == 400 || (decided && asInt(counter) > 0x140)) {
        shuffleCourses(kit);
        counter = 400;
        flag = 4;
      }
    }
  }
  if (kit.word(word::kSubMode) == 1 && kit.listCancel(kCancelB, 0) != 0) {
    counter = 0;
    flag = 0;
    if (record.gp_milestones == 0) {
      kit.layoutBlock(kLayoutB, kit.state().outside[outside_word::kLayoutPage]);   // the argument is `*0x1E306E8`, the loader's pointer: not in any trace block
      kit.enterScreen(kEnterModeList, 0x1A, 4, 1);
    }
  }
  ++timer24;
  if (counter != 299) ++counter;
}

// The big letters of the round list: the class's letters sliding in over the dark box, and the four boxes.
void roundListLetters(MenuKit& kit, int c) {
  kit.colourSave(kSave1, 0, 0xF3);
  if (c == 0x12D) kit.sound(kCueRoundIn, SoundFn::Cue, {8, 0xFFFF, 3});
  float depth = 0.0f;
  if (c > 299) {
    const float slideX = kit.gauge(kLetterGauge, c - 300, 100, 0x168);
    const float ease = kit.gaugeEased(kLetterEase, c - 300, 0x10, 0x14, 100, 0x2F);
    kit.colourFade(kLetterFade, 0xF3, toInt(127.0f - ease));
    const float rise = kit.gauge(kLetterDepth, c - 300, 0x50, 2);
    depth = 2.5f - rise;
    letters(kit, kLetterDepth, 0, (slideX - 100.0f) + 80.0f, 192.0f, depth);
  }
  kit.colourRestore(kRestore1, 0, 0xF3);
  kit.colourSave(kSave2, 0, 0xF3);
  const float depthLimit = runner::tableReal(kit, 0x3334D8);
  if (c > 299 && depth <= depthLimit) {
    const float slideB = kit.gauge(kDarkenGaugeA, c - 300, 100, -0xB4);
    const float dim = kit.gauge(kDarkenGaugeB, c - 300, 100, 0x7F);
    runner::colourDarken(kit, 0x60, toInt(127.0f - dim));
    letters(kit, kDarken, 1, slideB + 300.0f, 192.0f, depthLimit);
  }
  kit.colourRestore(kRestore2, 0, 0xF3);
  for (int i = 0; i < 4; ++i) {
    if (runner::prefixHalf(kit, kClassAddress) != 4 || i < 1) {
      kit.colourSave(kSave3, 0, 0xF3);
      const float slide = kit.gauge(kBoxGaugeA, c - 0x154, 0x3C, 0xB4);
      const float fade = kit.gauge(kBoxGaugeB, c - 0x154, 0x3C, 0x7F);
      kit.colourFade(kBoxFade, 0xF3, toInt(127.0f - fade));
      letters(kit, kSave3, 2, slide + 50.0f, static_cast<float>(i) * 52.0f + 110.0f, runner::tableReal(kit, 0x3334DC));
      kit.colourRestore(kRestore3, 0, 0xF3);
    }
  }
}

// The line across the list, and the title of the chosen class or the EXTRA rows.
void roundListTitle(MenuKit& kit, ClassRound& s, int c, std::uint32_t selV, int difficulty) {
  std::uint32_t line = kit.colour(kLineColour, 0xF3);
  line = line + asWord(toInt(kit.gaugeEased(kLineEase, c - 0xA0, 0x3C, 0x8C, 200, 0x7F))) * 0x1000000u - 0x80000000u;
  gradientLine(kit, kLine, 0x60, 0x122, 0x220, 0x122, line, line, 0xFFFFFF);
  const int slide = toInt(kit.gauge(kSlide, c - 300, 100, -0xB4));
  if (scrolls(selV)) extraRows(kit, s, c, slide);
  else classTitle(kit, c, slide, selV, difficulty);
}

// The bars across the screen.
void roundListBars(MenuKit& kit, int c, std::uint32_t selV) {
  const std::uint32_t barColour = kit.colour(kRuleColour, 0xF3);
  const std::uint32_t rule = barColour + asWord(toInt(kit.gaugeEased(kRuleEase, c - 0xA0, 0x3C, 0x8C, 200, 0x7F))) * 0x1000000u - 0x80000000u;
  const int g0 = toInt(kit.gauge(kRuleGauge[0], c - 0xA0, 0x3C, 0x280));
  gradientLine(kit, kRuleLine[0], 0, 0xB0, g0, 0xB0, rule, rule, 0xFFFFFF);
  const int g1 = toInt(kit.gauge(kRuleGauge[1], c - 0xA0, 0x3C, 0x280));
  gradientLine(kit, kRuleLine[1], 0, 0xB2, g1, 0xB2, rule, rule, 0xFFFFFF);
  const int g2 = toInt(kit.gauge(kRuleGauge[2], c - 0xA0, 0x3C, 0x280));
  gradientLine(kit, kRuleLine[2], 0x280, 0xCE, 0x280 - g2, 0xCE, rule, rule, 0xFFFFFF);
  const int g3 = toInt(kit.gauge(kRuleGauge[3], c - 0xA0, 0x3C, 0x280));
  gradientLine(kit, kRuleLine[3], 0x280, 0xD0, 0x280 - g3, 0xD0, rule, rule, 0xFFFFFF);
  const int tint = asInt(selV) + 0x71;
  kit.colourSave(kBarSave, 0, tint);
  kit.colourFade(kBarFade, tint, toInt(127.0f - kit.gaugeEased(kBarEase, c - 0xA0, 0x3C, 0x8C, 200, 0x68)));
  const std::uint32_t tintColour = kit.colour(kBarColour, tint);
  kit.fill(kBarFill, kRect, 0, 0xB3, 0x280, 0x1C, tintColour, 0xFFFFFF, 1);
  kit.colourRestore(kBarRestore, 0, tint);
}

// The heading and the three lines at the foot.
void roundListFoot(MenuKit& kit, int c, std::uint32_t selV) {
  const std::uint32_t headerRef = exeText(kFmtHeader);
  runner::textFaded(kit, kHeadA, 0, 0x10, 0x43, 0xFB, toInt(kit.gauge(kHeadGaugeA, c - 300, 0x3C, 0x7F)), headerRef);
  runner::textFaded(kit, kHeadB, 0, 0x12, 0x45, 0xF6, toInt(kit.gauge(kHeadGaugeB, c - 300, 0x3C, 0x7F)), headerRef);
  const std::uint32_t titleTwo = exeText(kFmtTitle);
  const int widthTwo = kit.textWidth(kHeadWidth, 0, titleTwo);
  runner::textFaded(kit, kHeadC, 0, -(widthTwo / 2) + 0x140, 0x6A, 0xFB, toInt(kit.gauge(kHeadGaugeC, c - 300, 0x3C, 0x7F)), titleTwo);
  runner::textFaded(kit, kHeadD, 0, -(widthTwo / 2) + 0x142, 0x6C, 0xF6, toInt(kit.gauge(kHeadGaugeD, c - 300, 0x3C, 0x7F)), titleTwo);
  kit.colourSave(kPlateSaveA, 0, 0xFB);
  kit.colourSave(kPlateSaveB, 1, 0xF6);
  kit.colourFade(kPlateFadeA, 0xFB, toInt(kit.gauge(kPlateGaugeA, c - 300, 0x3C, 0x7F)));
  kit.colourFade(kPlateFadeB, 0xF6, toInt(kit.gauge(kPlateGaugeB, c - 300, 0x3C, 0x7F)));
  classPlate(kit, kPlateColourA, 0xFB, 0x7A, 0x91, selV);
  classPlate(kit, kPlateColourB, 0xF6, 0x7C, 0x93, selV);
  kit.colourRestore(kPlateRestoreA, 0, 0xFB);
  kit.colourRestore(kPlateRestoreB, 1, 0xF6);
  const std::uint32_t lineRefs[3] = {exeText(kFmtLineA), exeText(kFmtLineB), exeText(kFmtLineC)};
  const int lineY[3] = {0x128, 0x136, 0x144};
  for (int i = 0; i < 3; ++i) {
    const int width = kit.textWidth(kLineWidth[i], 5, lineRefs[i]);
    runner::textFaded(kit, kLineTextA[i], 5, -(width / 2) + 0x140, lineY[i], 0xFB, easeAlpha(kit, kLineEaseA[i], c), lineRefs[i]);
    runner::textFaded(kit, kLineTextB[i], 5, -(width / 2) + 0x142, lineY[i] + 2, 0xF6, easeAlpha(kit, kLineEaseB[i], c), lineRefs[i]);
  }
}

}  // namespace

MenuResult roundList(MenuKit& kit, ClassRound& s, int classRow) {
  (void)classRow;
  roundListInput(kit, s);
  const int c = asInt(kit.word(word::kCounter));
  roundListLetters(kit, c);
  const std::uint32_t selV = kit.word(word::kSelV);
  roundListTitle(kit, s, c, selV, kit.record().difficulty);
  roundListBars(kit, c, selV);
  roundListFoot(kit, c, selV);
  runner::classBackdrop(kit, 0, c - 300);
  return MenuResult{};
}


}  // namespace kamata::ui::menu::class_round
