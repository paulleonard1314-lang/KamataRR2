#include "ui/menu/screens/online/online.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "assets/mod_car.h"
#include "assets/rr2_tours.h"
#include "assets/team_career.h"
#include "online/room.h"
#include "online/room_code.h"
#include "online/typing.h"
#include "ui/menu/kit/ext/course_list.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/prelude.h"
#include "ui/menu/kit/ext/runner_flow.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/screens/online/online_pages.h"
#include "ui/menu/screens/online/online_words.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/screens/team_career/team_career_pages.h"

namespace kamata::ui::menu {

namespace {

namespace runner = kit::ext::runner;
namespace words = online_words;
using assets::team::setText;
using career_pages::PaintChoice;
using career_pages::Row;
using online::RoomNotice;
using online::RoomState;

constexpr Site kSite = runner::kSiteAddition;

// The state word: the pages. The car select counts it up when a car is chosen and down when it is left, so its three stand together.
enum State : std::uint32_t {
  kEnter = 0,
  kMenu = 101,
  kWaiting = 102,      // the maker's: the room's code
  kReplyCode = 103,    // the maker's: the guest's own code
  kJoinCode = 104,     // the guest's: the room's code
  kJoining = 105,
  kRoom = 106,
  kStarting = 107,     // both PCs' entries of the race are on their way
  kRaced = 108,        // the race has ended: what the menus come back to
  kNotice = 109,
  kCarLeft = 110,
  kCar = 111,
  kCarChosen = 112,
};
enum Sub : std::uint32_t { kFadingIn = 0, kOpen = 1, kLeaving = 2, kCancelling = 3 };
enum MenuRow : std::uint32_t { kMake, kJoin, kCarRow, kExit };

constexpr int kModeListScreen = 0x1A, kModeListGroup = 4;
constexpr int kHintList = 2, kHintOkCancel = 0xC, kHintOk = 0xB;
constexpr std::int32_t kRefusedCue = 0x235, kPageCue = 2;
constexpr std::size_t kTexts = 0x200;   // of the information line's (assets::team::setText), after the career's
constexpr online::Milliseconds kLongAsked = 60000;   // a guest: by then the two codes have had their time
constexpr std::uint32_t kNoLetter = 0xFF;
constexpr std::uint32_t kLetters = static_cast<std::uint32_t>(online::kCodeAlphabet.size());
constexpr std::int32_t kMostLaps = 9, kMostRivals = 3;

// The screen's own words (its pool).
struct Local {
  std::array<char, 16> typed{};            // the code's letters so far
  std::uint32_t count = 0;                 // of them
  std::uint32_t letter = kNoLetter;        // the one a controller is choosing, in the alphabet
  std::uint32_t refused = 0;               // the information line shows a refusal until something changes
  std::uint32_t copied = 0;                // the code shown is in the clipboard
  std::uint32_t inRoom = 0;                // the car select goes back to the room
  std::uint32_t row = 0;                   // the row the page comes back to
  std::uint32_t otherGame = 0;             // the two PCs' games are not alike: said, and then the room is left
  std::uint32_t started = 0;               // the last race this screen started
  std::array<std::uint32_t, 2> wins{};     // of the room's races: this player's (or the team's), and the others'
};

std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
void cue(MenuKit& kit, std::int32_t id) { kit.sound(kSite, SoundFn::Cue, {id, 0xFFFF, 3}); }
void say(MenuKit& kit, std::size_t slot, const std::string& text) { kit.word(word::kTextId) = setText(kTexts + slot, text); }

void openPage(MenuKit& kit, std::uint32_t state, std::uint32_t row = 0) {
  kit.word(word::kState) = state;
  kit.word(word::kSubMode) = kFadingIn;
  kit.word(word::kCounter) = 0;
  kit.word(word::kTimer20) = 0;
  kit.word(word::kSelV) = row;
  kit.word(word::kSelH) = 0;
  kit.word(word::kFlag) = 0;
}

void openLit(MenuKit& kit, std::uint32_t state, std::uint32_t row = 0) {   // after a screen of another kind: the strips and the menus' music are back
  kit.word(word::kPrelude) = kPreludeProfileAndHelp;
  runner::restoreMenuMusic(kit, kSite, kSite);
  openPage(kit, state, row);
}

// ---- A page's fades and decision ---------------------------------------------------------------------------------------------------------------------------------------------------------------------
enum class Answer { None, Chosen, Cancelled };

Answer stepPage(MenuKit& kit, Local& local, bool open, bool cancels) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  ++kit.word(word::kCounter);
  if (sub == kFadingIn) {
    if (kit.fadeInStep(kSite) == 1) sub = kOpen;
    return Answer::None;
  }
  if (sub == kOpen) {
    if (!open && kit.pads().pad[0].decision != 0) {
      cue(kit, kRefusedCue);
      local.refused = 1;
      return Answer::None;
    }
    if (kit.listConfirm(kSite, 0) != 0) sub = kLeaving;
    else if (cancels && kit.listCancel(kSite, 0) != 0) sub = kCancelling;
  }
  if (sub != kLeaving && sub != kCancelling) return Answer::None;
  if (!kit.fadeOutStep(kSite)) return Answer::None;
  return sub == kLeaving ? Answer::Chosen : Answer::Cancelled;
}

bool moveRow(MenuKit& kit, Local& local, std::size_t rows) {
  hintSet(kit, kSite, kHintList);
  ++kit.word(word::kTimer20);
  if (kit.word(word::kSubMode) != kOpen || !kit.listNav(kSite, static_cast<int>(rows), 0, 0, 0)) return false;
  kit.word(word::kTimer20) = 0;
  local.refused = 0;
  return true;
}

int sideStep(MenuKit& kit) {   // left or right, held ones repeated
  if (kit.word(word::kSubMode) != kOpen) return 0;
  const std::uint16_t pad = kit.pads().pad[0].repeat;
  return (pad & kPadRight) != 0 ? 1 : (pad & kPadLeft) != 0 ? -1 : 0;
}

// ---- The first page ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void openCarSelect(MenuKit& kit, Local& local, bool inRoom) {
  local.inRoom = inRoom ? 1 : 0;
  local.row = kit.word(word::kSelV);
  enterSelectCar(kit, static_cast<std::size_t>(findScreenByName("select_car")), SelectCarArgs{});
  openPage(kit, kCar);
}

void openTyping(MenuKit& kit, Local& local, std::uint32_t state) {
  local.typed.fill(0);
  local.count = 0;
  local.letter = kNoLetter;
  local.refused = 0;
  openPage(kit, state);
}

std::string ownCar(MenuKit& kit) {
  online::PlayerCard card;
  const std::int32_t mod = assets::chosenModRow();
  if (const assets::ModCarPack* pack = assets::modCarOfRow(mod); pack != nullptr && assets::modBaseRowOfRow(mod) == kit.record().selected_car) card.car = pack->displayName;
  card.row = kit.record().selected_car;
  return words::carName(kit, card);
}

void stepMenu(MenuKit& kit, Local& local) {
  const bool usable = online::room().usable();
  const std::vector<Row> rows = {{"CREATE ROOM", "make a code for a friend.", usable}, {"JOIN ROOM", "type a friend's code.", usable}, {"CAR", ownCar(kit), true}, {"EXIT", "return to the race modes.", true}};
  constexpr std::array<const char*, 4> kLines = {"Make a room for two and give its code to a friend. The two games connect directly, with no server and no account.",
                                                "Join the room of a friend with the code it shows.", "Choose the car you race online.", "Return to the race mode menu."};
  moveRow(kit, local, rows.size());
  const std::uint32_t row = kit.word(word::kSelV) % rows.size();
  if (local.refused != 0) say(kit, 9, "The network is not available in this run.");
  else say(kit, row, kLines[row]);
  const Answer answer = stepPage(kit, local, rows[row].open, true);
  career_pages::drawList(kit, "ONLINE", rows, true, "2 PLAYERS");
  if (answer == Answer::None) return;
  if (answer == Answer::Cancelled || row == kExit) {
    kit.enterScreen(kSite, kModeListScreen, kModeListGroup, 1);
    return;
  }
  local.wins = {};
  local.started = 0;
  if (row == kMake) {
    local.copied = 0;
    online::room().make(0);
    openPage(kit, kWaiting);
  } else if (row == kJoin) {
    openTyping(kit, local, kJoinCode);
  } else {
    openCarSelect(kit, local, false);
  }
}

// ---- The codes ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void leaveRoom(MenuKit& kit) {
  online::room().leave();
  openPage(kit, kMenu, 0);
}

// What the room's state makes of a page that waits for the other player. True: another page is open.
bool followRoom(MenuKit& kit, Local& local) {
  const RoomState state = online::room().state();
  if (state == RoomState::Connected) {
    cue(kit, kPageCue);
    local.otherGame = 0;
    openPage(kit, kRoom);
    return true;
  }
  if (state == RoomState::Closed) {
    openPage(kit, kNotice);
    return true;
  }
  return false;
}

void copyOnce(Local& local, const std::string& code, std::uint32_t mark) {
  if (local.copied == mark || code.empty()) return;
  online::typing().copyOut(code);
  local.copied = mark;
}

// What the maker does next, with what stands in the friend's way when the game knows it.
std::string waitingLine(const online::Room& room) {
  if (room.notice() == RoomNotice::OtherVersion) return "Your friend has another version of the game. You both need the same one.";
  if (room.knocking()) return "Letting your friend in. This can take a minute.";
  const online::RoomPath path = room.path();
  if (!path.seen && !path.opened) return "The internet did not answer. This code works on your home network only.";
  if (path.strict && !path.opened) return "Your network may keep your friend out. If they cannot get in, let them create the room.";
  if (path.walled) return "Windows Firewall is blocking the game. Allow it, or press OK to type the code your friend is shown.";
  return "Give this code, already copied, to your friend. If they are shown a code too, press OK to type it.";
}

std::string joiningLine(const online::Room& room, bool replies) {
  if (!replies) return "Asking the room to let you in.";
  if (room.waited() >= kLongAsked) return "Still no answer. Do you have the same version of the game? If so, try creating the room yourself.";
  return "No answer yet. Send this code, already copied, to your friend, who presses OK and types it.";
}

void stepWaiting(MenuKit& kit, Local& local) {
  const std::string code = online::room().code();
  copyOnce(local, code, 1);
  hintSet(kit, kSite, kHintOkCancel);
  say(kit, 10, code.empty() ? "Looking for the way out of your network." : waitingLine(online::room()));
  const Answer answer = stepPage(kit, local, !code.empty(), true);
  online_pages::drawCode(kit, "CREATE ROOM", code.empty() ? "OPENING THE ROOM" : "ROOM CODE", code, -1,
                         code.empty() ? std::vector<std::string>{} : std::vector<std::string>{"waiting for the other player..."}, "");
  if (answer == Answer::Cancelled) leaveRoom(kit);
  else if (answer == Answer::Chosen) openTyping(kit, local, kReplyCode);
  else followRoom(kit, local);
}

void typeLetters(MenuKit& kit, Local& local) {
  if (kit.word(word::kSubMode) != kOpen) return;
  online::typing().want();
  const std::uint32_t before = local.count;
  for (const char typed : online::typing().take()) {
    if (typed == online::Typing::kErase) {
      if (local.count > 0) --local.count;
      local.refused = 0;
    } else if (const auto letter = online::codeLetter(typed); letter && local.count < online::kCodeLetters) {
      local.typed[local.count++] = *letter;
    } else {
      continue;
    }
    local.letter = kNoLetter;
  }
  const std::uint16_t pad = kit.pads().pad[0].repeat;
  if ((pad & kPadLeft) != 0 && local.count > 0) {
    --local.count;
    local.refused = 0;
  }
  if ((pad & (kPadUp | kPadDown)) != 0 && local.count < online::kCodeLetters) {
    const std::uint32_t from = local.letter == kNoLetter ? ((pad & kPadUp) != 0 ? kLetters - 1 : 0) : local.letter;
    local.letter = (pad & kPadUp) != 0 ? (from + 1) % kLetters : (from + kLetters - 1) % kLetters;
    cue(kit, 0);
  }
  const bool takes = local.letter != kNoLetter && ((pad & kPadRight) != 0 || kit.pads().pad[0].decision != 0);
  if (takes && local.count < online::kCodeLetters) {
    local.typed[local.count++] = online::kCodeAlphabet[local.letter];
    if (local.count == online::kCodeLetters) local.letter = kNoLetter;
  }
  if (local.count != before) cue(kit, kPageCue);
}

void stepTyping(MenuKit& kit, Local& local, bool joins) {
  const bool choosing = local.letter != kNoLetter;   // before this tick's keys: the press that takes a letter is not the page's
  typeLetters(kit, local);
  const std::string letters(local.typed.begin(), local.typed.begin() + static_cast<std::ptrdiff_t>(local.count));
  const bool whole = local.count == online::kCodeLetters && !choosing;
  const bool good = whole && online::readCode(letters).has_value();
  hintSet(kit, kSite, kHintOkCancel);
  if (local.refused != 0 && whole) say(kit, 11, "This is not a code. Check its letters.");
  else say(kit, 12, "Type the code or paste it with Ctrl+V. On a controller, up and down choose a letter and right takes it.");
  Answer answer = Answer::None;
  if (choosing && kit.pads().pad[0].decision != 0 && kit.word(word::kSubMode) == kOpen) ++kit.word(word::kCounter);   // the letter's
  else answer = stepPage(kit, local, good, true);
  std::string shown = letters;
  if (local.letter != kNoLetter) shown += online::kCodeAlphabet[local.letter];
  shown.resize(online::kCodeLetters, ' ');
  online_pages::drawCode(kit, joins ? "JOIN ROOM" : "CREATE ROOM", joins ? "ROOM CODE" : "YOUR FRIEND'S CODE", online::codeText(shown), asInt(local.count), {}, "");
  if (joins) {
    if (answer == Answer::Cancelled) openPage(kit, kMenu, kJoin);
    if (answer != Answer::Chosen) return;
    local.copied = 0;
    online::room().join(letters, 0);
    openPage(kit, kJoining);
    return;
  }
  if (answer == Answer::Chosen) online::room().reply(letters);
  if (answer != Answer::None) openPage(kit, kWaiting);
  else followRoom(kit, local);
}

void stepJoining(MenuKit& kit, Local& local) {
  const std::string reply = online::room().replyCode();
  copyOnce(local, reply, 2);
  hintSet(kit, kSite, kHintOkCancel);
  say(kit, 13, joiningLine(online::room(), !reply.empty()));
  const Answer answer = stepPage(kit, local, false, true);
  local.refused = 0;
  online_pages::drawCode(kit, "JOIN ROOM", reply.empty() ? "ROOM CODE" : "YOUR CODE", reply.empty() ? online::room().code() : reply, -1, {"connecting..."}, "");
  if (answer == Answer::Cancelled) leaveRoom(kit);
  else followRoom(kit, local);
}

// ---- The room ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
enum class Seat { Mode, Course, Time, Laps, Rivals, Car, Start, Exit };

std::vector<int> coursesOf(MenuKit& kit) { return kit::ext::course_list::listedCourses(runner::SlotBytes(kit)); }

// The race of a new room, or one that says what cannot be raced: put right before it is shown.
online::RaceCard racePutRight(online::RaceCard race) {
  if (race.kind == online::MatchKind::Coop) race.rivals = std::max(race.rivals, 1);   // a team needs someone to beat
  if (race.course >= online::kRr2Course && static_cast<std::size_t>(race.course - online::kRr2Course) >= assets::rr2TourCourses().size()) race.course = 0;
  return race;
}

void changeRace(MenuKit& kit, online::RaceCard& race, Seat seat, int step) {
  switch (seat) {
    case Seat::Mode: race.kind = race.kind == online::MatchKind::Versus ? online::MatchKind::Coop : online::MatchKind::Versus; break;
    case Seat::Course: {
      const std::vector<int> list = coursesOf(kit);
      const int count = static_cast<int>(list.size()), at = static_cast<int>(std::find(list.begin(), list.end(), race.course) - list.begin()) % count;
      race.course = list[static_cast<std::size_t>((at + step + count) % count)];
      break;
    }
    case Seat::Time: race.timeOfDay = (race.timeOfDay + step + 3) % 3; break;
    case Seat::Laps: race.laps = (race.laps - 1 + step + kMostLaps) % kMostLaps + 1; break;
    case Seat::Rivals: {
      const std::int32_t least = race.kind == online::MatchKind::Coop ? 1 : 0, count = kMostRivals + 1 - least;
      race.rivals = (race.rivals - least + step + count) % count + least;
      break;
    }
    case Seat::Car:
    case Seat::Start:
    case Seat::Exit: return;
  }
  cue(kit, kPageCue);
}

// The race begins: a number for it, the draw of its chances, the wait between a controller and the race that the connection needs, and the course's music.
void startRace(MenuKit& kit, online::RaceCard race) {
  constexpr std::int32_t kGameTracks = 14, kFirstRaceTrack = 6;
  ++race.race;
  if (race.race == 0) race.race = 1;
  race.seed = static_cast<std::uint16_t>(runner::gameRandom(kit, kSite));
  race.delay = online::room().delayFor();
  race.extraChaseCamera = true;   // the view button has all the cameras for both: whose settings turn the third one on cannot matter here
  race.music = race.seed % kGameTracks;
  if (race.course >= online::kRr2Course) {
    const std::string& music = assets::rr2TourCourses()[static_cast<std::size_t>(race.course - online::kRr2Course)].music;
    const auto& tracks = assets::modTracks();
    const auto at = std::find_if(tracks.begin(), tracks.end(), [&](const assets::ModTrack& t) { return t.file.stem().string() == music; });
    if (!music.empty() && at != tracks.end()) race.music = assets::kModStreamIdFirst + static_cast<std::int32_t>(at - tracks.begin()) - kFirstRaceTrack;
  }
  online::room().setRace(race);
}

PaintChoice choiceOf(MenuKit& kit, const online::RaceCard& race, Seat seat, bool maker, bool ready, bool canStart, bool shared) {
  switch (seat) {
    case Seat::Mode: return {.label = "MODE", .value = race.kind == online::MatchKind::Coop ? "CO-OP" : "VS", .open = maker};
    case Seat::Course: return {.label = "COURSE", .value = words::courseName(kit, race.course), .open = maker};
    case Seat::Time: return {.label = "TIME", .value = words::courseHasTimes(race.course) ? words::timeName(race.timeOfDay) : "OF THE COURSE", .open = maker && words::courseHasTimes(race.course)};
    case Seat::Laps: return {.label = "LAPS", .value = std::to_string(race.laps), .open = maker};
    case Seat::Rivals: return {.label = "RIVALS", .value = words::rivalsName(race.rivals), .open = maker};
    case Seat::Car: return {.label = "CAR", .value = "", .open = maker || !ready};
    case Seat::Start: return maker ? PaintChoice{.label = "START", .value = "", .open = canStart} : PaintChoice{.label = ready ? "NOT READY" : "READY", .value = "", .open = ready || shared};
    case Seat::Exit: return {.label = "EXIT", .value = ""};
  }
  return {};
}

const char* lineOf(Seat seat, bool maker, bool ready, bool otherReady, bool shared, const online::RaceCard& race) {
  if (seat == Seat::Start && !shared) return "Only your game has this car. Choose another one.";
  if (!maker && (seat == Seat::Mode || seat == Seat::Course || seat == Seat::Time || seat == Seat::Laps || seat == Seat::Rivals)) return "The one who made the room chooses the race.";
  switch (seat) {
    case Seat::Mode: return race.kind == online::MatchKind::Coop ? "The two of you race as one team against the teams of the computer. The points of both cars count." : "The two of you race against each other.";
    case Seat::Course: return "Left and right change the course.";
    case Seat::Time: return words::courseHasTimes(race.course) ? "Left and right change the time of day." : "This course has a time of day of its own.";
    case Seat::Laps: return "Left and right change the number of laps.";
    case Seat::Rivals: return "Left and right change the cars of the computer.";
    case Seat::Car: return ready && !maker ? "Choose NOT READY first." : "Choose the car you race.";
    case Seat::Start: return !maker ? (ready ? "Waiting for the start of the race." : "Tell the other player that you are ready.") : otherReady ? "Start the race." : "Waiting for the other player to be ready.";
    case Seat::Exit: return "Leave the room.";
  }
  return "";
}

void drawRoom(MenuKit& kit, const std::vector<PaintChoice>& choices, const online::PlayerCard& mine, const std::optional<online::PlayerCard>& other) {
  online::Room& room = online::room();
  std::vector<online_pages::Seat> seats(2);
  const auto me = static_cast<std::size_t>(room.player());
  seats[me] = {.name = words::playerName(room.player()), .car = words::carName(kit, mine), .state = me == 0 ? "" : mine.ready ? "READY" : "CHOOSING", .ready = mine.ready};
  seats[1 - me] = {.name = words::playerName(1 - room.player()), .car = other ? words::carName(kit, *other) : "", .state = me == 1 ? "" : other && other->ready ? "READY" : "CHOOSING", .ready = other && other->ready};
  online_pages::drawSeats(kit, seats);
  const std::int32_t row = assets::isModCarRow(assets::chosenModRow()) && assets::modBaseRowOfRow(assets::chosenModRow()) == kit.record().selected_car ? assets::chosenModRow() : kit.record().selected_car;
  career_pages::drawPaintShop(kit, room.race().kind == online::MatchKind::Coop ? "ONLINE CO-OP" : "ONLINE VS", choices, row, std::to_string(room.roundTrip()) + " MS");
}

std::vector<Seat> seatsOf() { return {Seat::Mode, Seat::Course, Seat::Time, Seat::Laps, Seat::Rivals, Seat::Car, Seat::Start, Seat::Exit}; }

void stepRoom(MenuKit& kit, Local& local) {
  online::Room& room = online::room();
  if (room.state() != RoomState::Connected) {
    openPage(kit, kNotice);
    return;
  }
  const bool maker = room.maker();
  online::PlayerCard mine = room.mine();
  const std::optional<online::PlayerCard> other = room.other();
  if (other && other->game != 0 && mine.game != 0 && other->game != mine.game) {
    local.otherGame = 1;
    openPage(kit, kNotice);
    return;
  }
  online::RaceCard race = maker ? racePutRight(room.race()) : room.race();
  if (race.race != 0 && race.race != local.started) {
    local.started = race.race;
    openPage(kit, kStarting);
    return;
  }
  const std::vector<Seat> seats = seatsOf();
  moveRow(kit, local, seats.size());
  const Seat seat = seats[kit.word(word::kSelV) % seats.size()];
  const bool otherReady = other && other->ready && other->game != 0 && mine.game != 0 && (race.race == 0 || other->left == race.race);
  const assets::ModCarPack* car = assets::isModCarRow(mine.row) ? assets::modCarOfRow(mine.row) : nullptr;
  const bool shared = car == nullptr || !car->onlyHere;   // the other PC has the car too
  std::vector<PaintChoice> choices;
  for (const Seat s : seats) choices.push_back(choiceOf(kit, race, s, maker, mine.ready, otherReady && shared, shared));
  if (const int step = sideStep(kit); step != 0 && choices[static_cast<std::size_t>(seat)].open) {
    if (maker) changeRace(kit, race, seat, step);
    race = racePutRight(race);
  }
  if (maker) room.setRace(race);
  say(kit, 20 + static_cast<std::size_t>(seat), lineOf(seat, maker, mine.ready, otherReady, shared, race));

  const bool acts = seat == Seat::Car || seat == Seat::Start || seat == Seat::Exit;
  const bool toggles = !maker && seat == Seat::Start && (mine.ready || shared);   // the page stays
  drawRoom(kit, choices, mine, other);
  if (toggles && kit.word(word::kSubMode) == kOpen && kit.pads().pad[0].decision != 0) {
    ++kit.word(word::kCounter);
    cue(kit, kPageCue);
    mine.ready = !mine.ready;
    room.show(mine);
    return;
  }
  const Answer answer = stepPage(kit, local, acts && choices[static_cast<std::size_t>(seat)].open, true);
  if (answer == Answer::None) return;
  if (answer == Answer::Cancelled || seat == Seat::Exit) leaveRoom(kit);
  else if (seat == Seat::Car) openCarSelect(kit, local, true);
  else if (otherReady && shared) startRace(kit, race);
  else openPage(kit, kRoom, kit.word(word::kSelV));   // the other changed their mind while the page faded
}

// The race waits for the two entries, then it is the host's: the menus come back to the page after it.
MenuResult stepStarting(MenuKit& kit, Local& local) {
  online::Room& room = online::room();
  const online::PlayerCard mine = room.mine();
  const std::optional<online::PlayerCard> other = room.other();
  const online::RaceCard race = room.race();
  if (room.state() != RoomState::Connected || !other) {
    openPage(kit, kNotice);
    return {};
  }
  say(kit, 30, "Now starting the race.");
  hintSet(kit, kSite, kHintOk);
  ++kit.word(word::kCounter);
  std::vector<PaintChoice> choices;
  for (const Seat s : seatsOf()) choices.push_back(choiceOf(kit, race, s, false, true, true, true));
  drawRoom(kit, choices, mine, other);
  if (mine.entryRace != race.race || other->entryRace != race.race) return {};
  local.row = kit.word(word::kSelV);
  openPage(kit, kRaced);
  MenuResult result;
  result.kind = MenuResultKind::RaceStart;
  result.payload[race_start::kMode] = race_start::kOnlineRace;
  return result;
}

void stepRaced(MenuKit& kit, Local& local) {
  const online::Room& room = online::room();
  const online::MatchResult result = room.result();
  const online::MatchKind kind = room.race().kind;
  if (kit.word(word::kCounter) == 0) {
    kit.word(word::kPrelude) = kPreludeProfileAndHelp;
    runner::restoreMenuMusic(kit, kSite, kSite);
    if (!result.finished || result.race != local.started) {   // left before its end
      openPage(kit, room.state() == RoomState::Connected ? kRoom : kNotice, asWord(static_cast<int>(Seat::Start)));
      return;
    }
    const auto teams = words::teamScores(words::finishers(result));
    const auto first = std::find_if(result.order.begin(), result.order.end(), [](std::int32_t entrant) { return entrant < 2; });
    const bool won = kind == online::MatchKind::Coop ? !teams.empty() && teams.front().players : first != result.order.end() && *first == room.player();
    ++local.wins[won ? 0 : 1];
  }
  hintSet(kit, kSite, kHintOk);
  say(kit, 31, "OK takes you back to the room.");
  const Answer answer = stepPage(kit, local, true, false);
  online_pages::drawResult(kit, result, kind, room.player(), asInt(local.wins[0]), asInt(local.wins[1]));
  if (answer != Answer::None) openPage(kit, room.state() == RoomState::Connected ? kRoom : kNotice, asWord(static_cast<int>(Seat::Start)));
}

// ---- What went wrong --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void stepNotice(MenuKit& kit, Local& local) {
  struct Said {
    const char* heading;
    const char* line;
  };
  const auto said = [&]() -> Said {
    if (local.otherGame != 0) return {"DIFFERENT GAMES", "Both players need the same version of the game and the same mods folder."};
    switch (online::room().notice()) {
      case RoomNotice::NoNetwork: return {"NO NETWORK", "The game could not reach the network. Check your connection and the firewall."};
      case RoomNotice::ConnectionLost: return {"CONNECTION LOST", "The other player's game no longer answers."};
      case RoomNotice::RoomFull: return {"ROOM FULL", "This room already has its two players."};
      case RoomNotice::OtherVersion: return {"DIFFERENT GAMES", "Both players need the same version of the game and the same mods folder."};
      case RoomNotice::RacesParted: return {"RACE STOPPED", "The two games stopped agreeing on the race, so the room was closed. Make another one to go on."};
      case RoomNotice::None:
      case RoomNotice::OtherLeft: break;
    }
    return {"ROOM CLOSED", "The other player left the room."};
  }();
  hintSet(kit, kSite, kHintOk);
  say(kit, 32, said.line);
  const Answer answer = stepPage(kit, local, true, false);
  career_pages::drawCard(kit, "ONLINE", said.heading, {}, false);
  if (answer == Answer::None) return;
  if (local.otherGame != 0) online::room().leave();
  local.otherGame = 0;
  online::room().clearNotice();
  openPage(kit, kMenu);
}

void stepCar(MenuKit& kit, Local& local) {
  stepSelectCar(kit, static_cast<std::size_t>(findScreenByName("select_car")));
  if (kit.word(word::kState) == kCar) return;
  kit.record().new_car_notice = 0;   // the car select's own word for a race it does not lead to
  openLit(kit, local.inRoom != 0 ? kRoom : kMenu, local.row);
}

}  // namespace

MenuResult stepOnline(MenuKit& kit, std::size_t row) {
  Local local = readPool<Local>(kit.state(), row);
  MenuResult result;
  switch (kit.word(word::kState)) {
    case kMenu: stepMenu(kit, local); break;
    case kWaiting: stepWaiting(kit, local); break;
    case kReplyCode: stepTyping(kit, local, false); break;
    case kJoinCode: stepTyping(kit, local, true); break;
    case kJoining: stepJoining(kit, local); break;
    case kRoom: stepRoom(kit, local); break;
    case kStarting: result = stepStarting(kit, local); break;
    case kRaced: stepRaced(kit, local); break;
    case kNotice: stepNotice(kit, local); break;
    case kCar: stepCar(kit, local); break;
    default:   // the way in
      local = Local{};
      online::room().leave();
      online::room().clearNotice();
      openLit(kit, kMenu);
      stepMenu(kit, local);
      break;
  }
  writePool(kit.state(), row, local);
  return result;
}

}  // namespace kamata::ui::menu
