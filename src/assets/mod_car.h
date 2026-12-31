#pragma once
// Cars added by a mod (RR2 project, not part of the original game): a car pack `mods/cars/<name>/car.kmc` beside the exe, made by the RR2 converter. A pack holds the car's
// meshes already in the units and frames of the game's car parts (1/16 m, y down, +z forward, the body from the rear axle, each wheel in its own frame), the part slots it fills
// in the layout of a base model of the game (whose level tables it is drawn with) and its textures as RGBA.
//
// Test hook (milestone M1): `mods/test_car.txt` names one pack; the first player's car of every race is drawn with it (its physics stay those of the car chosen in the menu).
// No original car is changed or removed.
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "assets/car_number.h"
#include "assets/geometry/mesh.h"
#include "assets/mod_handling.h"
#include "assets/sound/sound_sample.h"
#include "core/outcome.h"
#include "core/vec4.h"

namespace kamata::assets {

// The model numbers the mod cars are drawn as: past every model of the game's tables (the car table names models up to 20).
inline constexpr std::int32_t kFirstModCarModel = 40;
inline constexpr std::size_t kMostModCars = 192;   // the packs taken from mods/cars.txt: a car's model number is kept in a byte
static_assert(kFirstModCarModel + kMostModCars <= 256);
inline constexpr std::uint16_t kModTextureBase = 0xF000;   // the texture keys of a pack's pictures: this plus the picture's number
inline constexpr std::uint16_t kModGlassKey = 0xFFFF;      // the palette field of a glass range's key (kind 3): the glass's own texture, hidden in the underbody's first call apart from the picture's other users

inline constexpr std::uint32_t kModBrakeGlowKind = 9;

struct ModCarPart {
  bool wheelSet = false;      // false: the body set
  std::uint8_t kind = 0;      // the part's: 0 body, 1 wheel, 2 fixed piece at a wheel, 3 glass
  std::uint16_t index = 0;    // the slot in the set
  std::vector<geometry::CarVertex> vertices;
  std::vector<std::uint32_t> indices;
  // A range's kind picks the base model's material it draws with: 0 paint (block type 6), 1 wheel, 2 fixed piece, 3 glass (type 8, the glass pass, source over by the picture's alpha), 4 head lamp (type 10)
  // and 5 tail and brake lamp (type 11): the lamps take their colour from the car's table, which the race lights.
  // RR2 project: 8, a lamp's lens (RR2's translucent cover over the lamps' glow): the paint, which writes no depth, so the glow behind it is not cut where its alpha is above the car pass's 0x40.
  // 9 (`kModBrakeGlowKind`), the brake disc's glow (type 15), which no pack holds: the reader makes it (mod_car.cpp, `addBrakeGlow`).
  struct Range { std::uint32_t first = 0, count = 0; std::int32_t texture = -1; std::uint32_t kind = 0; };
  std::vector<Range> ranges;
};

struct ModCarPicture {
  std::uint32_t width = 0, height = 0;
  std::vector<std::uint32_t> rgba;   // red in the low byte, as RenderTexture holds it
  std::vector<std::uint8_t> paintMask;   // empty, or a byte a texel: how much of the car's paint colour adds to the texel (0 none, 255 all)
};

struct ModCarPack {
  std::filesystem::path folder;  // mods/cars/<pack>, for its optional HUD
  std::string name;        // the pack's folder
  // The menu's facts (car.txt beside car.kmc, `key = value` lines): the name the menus show, its team, and the car table row of the game the car borrows its class, variant,
  // engine and sounds from (its physics: milestone M2).
  std::string displayName, team;
  std::int32_t baseRow = 0;
  // `maker = N`: the maker's nameplate the car select shows (the index the game's model record holds at +0xB; -1, the default, the base model's).
  std::int32_t maker = -1;
  // `description = ...`: the information line's text for the car (plain ASCII, word-wrapped into pages of two lines); empty: the base model's.
  std::string description;
  // Its own engine (car.txt): `engine = V6 3.0 TWIN TURBO` (the turntable's engine name), `engine_cc = 2997`, and the sim's: `redline = 9000` (the engine's top revs: the base engine's torque
  // curve and shift points stretched to it, the torque scaled so the power at a speed stays the base's), `power = 1.02` (the torque times this). Unsaid: the base engine's.
  std::string engineName;
  // `engine_code = AS-60V12`: the engine's code in the game's style (KA-18FT), which the colour, gearbox and engine pages show in place of the base car's engine.
  std::string engineCode;
  // The information line's text for its engine, made of its names when the cars are read ("RC410's STANDARD class 4.0 liter V6 TURBO engine.", as the game words its own); empty: the base car's.
  std::string engineText;
  // `exhaust = x y z, x y z, ...`: the exhaust tips (metres, the body's frame: y down, +z forward, origin at the rear axle), which the exhaust flames come from (moved into the car's frame by its centre offset, load/disc_game.cpp) in place of
  // the class's spots (RR2 project; empty: the class's)
  std::vector<std::array<float, 3>> exhausts;
  std::int32_t engineCc = 0;
  float redline = 0.0f;
  float power = 1.0f;
  // How much faster than the game's car its handling names (`modSheetRow`) the car is on a long straight, by column (Standard, Extra, Oval): the loader works it out (load/mod_top_speed.h).
  std::array<float, 3> topSpeedShare = {1.0f, 1.0f, 1.0f};
  // `engine_sound = fiera_0`: the car's own engine sound (mods/engines/fiera_0.kme, `ModEngineSound`), its index in `modEngineSounds`; -1: the base car's.
  std::int32_t engineSound = -1;
  // `engine_sound_ai = fiera_0_com`: the sound when a computer drives the car (RR2's lighter sounds of its computer cars); -1: `engineSound`.
  std::int32_t engineSoundAi = -1;
  // `engine_model = fiera_0`: the engine the menus show for the car (mods/engine_models/fiera_0.kem, assets/mod_engine_model.h), its index there; -1: the base car's.
  std::int32_t engineModel = -1;
  // `handling = fortune mass=0.90 ...`: how the car drives when a player has it (assets/mod_handling.h); none: as its base row's car.
  std::optional<ModHandling> handling;
  // `paint = RRGGBB`: the car's own colour in place of its driver's, for the cars RR2 is known by one of (a team career's livery still covers it).
  std::optional<std::array<std::uint8_t, 3>> paint;
  // `lower = METRES`: the car is drawn this much nearer the road than the game puts it, for tyres far from the size of the game's own (RR2's micro cars; less than 0: larger tyres). The picture's
  // alone: the sim keeps the game's tyre.
  float lower = 0.0f;
  // `lamp = X Y Z`: the middle of the right head lamp's lens in the body's frame, metres (a pop-up one's when it is open): where the lamp glow is, and the lamps' light. Without it, where the base model has its own.
  std::optional<std::array<float, 3>> lamp;
  bool duelOnly = false;        // `opened_by = duel` in cars.txt (`ModFamily`): no computer car but the rival of its own duel (`Rr2Tour::duel`)
  bool onlyHere = false;        // `only_here` in cars.txt (`ModFamily`): this PC's own car
  std::int32_t baseModel = 0;   // the game's model whose level tables and part layout the pack follows
  // The car's own measures for the sim, in metres in the body's frame (as the body file's record, sim/car_model_record.h): the wheels' anchors (0 and 1 the front pair,
  // -x first) and the body's sides and reaches. They replace the menu car's for the car the pack draws, so the wheels turn where the pack's arches are.
  float anchors[4][3]{};
  float sideFirst = 0, sideSecond = 0, reachRear = 0, reachFront = 0;
  // The extra pieces' hinges (RR2's pop-up lamps, drawn in the base model's extra slots: base model 4, Solare): the piece (0 the left, 1 the right), its point in the body's frame (mesh units)
  // and the scale of the game's lamp turn (the car's status amount) the piece turns by about x.
  struct Hinge {
    std::uint32_t piece = 0;
    float point[3]{};
    float scale = 1.0f;
    float fixedTurn = 0.0f;   // KMC7: turned about y by this after the lamp's turn about x (RR2's lids lie in boxes turned on the hood)
  };
  std::vector<Hinge> hinges;
  std::vector<ModCarPicture> pictures;
  std::vector<ModCarPart> parts;
  // Where its liveries show a number (mods/number_plates.txt, assets/car_number.h): repainted with the number of the car it is drawn as. None: the painted number stays.
  std::vector<CarNumberPlate> numberPlates;
};

// A maker's logo a mod adds (mods/logos/<NAME>.klg: 'KLG1', width, height, the offset it is drawn at, RGBA): `maker = NAME` in a car.txt names it. The host appends each to the menus'
// sprites (host/menu_data.cpp); the car select draws a mod maker kModMakerFirst + k as the sprite modMakerSprite(k).
struct ModLogo {
  std::string name;
  std::int32_t width = 0, height = 0, x = 0, y = 0;
  std::vector<std::uint8_t> rgba;
};
inline constexpr std::int32_t kModMakerFirst = 0x40;
const std::vector<ModLogo>& modLogos();
void setModMakerSpriteBase(std::int32_t firstSprite);
std::int32_t modMakerSprite(std::int32_t maker);   // the menus' sprite of a mod maker (kModMakerFirst + k), or -1

// A mod car's own engine sound (mods/engines/<name>.kme: 'KME1'): its samples (PCM at the mixer's rate, looped) and the layers RR5's engine sound plays them by (sim/engine_bank.h): for each,
// the set (0 off the throttle, 1 on it), the part (0 to 15), the sample (`tone`), and the two curves of 12 points. The curves' revs are per mille of `redRev` (the sound's own red line); the
// loader turns them into the revs of the car's engine (its red line is the sound's `maxRev`). The pitch curve is in 128ths of a note over `pitchNote` (`pitchSpan` 128), the note 60 the sample's own rate.
struct ModEngineLayer {
  std::int32_t set = 0, part = 0, tone = 0;
  std::int16_t pitchNote = 60, pitchSpan = 128;
  std::array<std::int16_t, 12> pitchRevs{}, pitchValues{}, volumeRevs{}, volumeValues{};
};
struct ModEngineSound {
  std::string name;
  float redRev = 0, maxRev = 0;
  std::vector<SoundSample> samples;
  std::vector<ModEngineLayer> layers;
};
const ModEngineSound* modEngineSound(std::int32_t index);
// The sound banks the mod engine sounds' samples stand in the race's tables as (group.sample.bank): this plus the sound's index (no archive entry is so high).
inline constexpr std::uint32_t kModSoundBankFirst = 0xF000;

// Extra music (mods/music.txt, a line each: `file.kms = TITLE`; the files in mods/music): streams in the game's format (two channels of the sample blocks interleaved in runs of 0x100 bytes,
// 48000 a second), offered by the course card and by the pause's sound page after the game's tracks; `file.artist = NAME` (optional) is what the sound page says under ARTIST. Track m is the stream id kModStreamIdFirst + m (archive entry kModStreamIdFirst - 1 + m: past the disc's).
struct ModTrack {
  std::string title;
  std::string artist;   // empty: none said
  std::filesystem::path file;
  std::uint64_t bytes = 0;
  // One of the player's own songs (mods/custom_music): an MP3, Ogg Vorbis, FLAC or WAV (assets/sound/song_file.h), not a stream in the game's format.
  bool song = false;
  std::shared_ptr<std::atomic<float>> gain;   // a song's: how loud to play it, 0 until `measureSong` has been asked
};
// The tracks of music.txt, then the player's songs in the order of their folders' and files' names (so that a song added changes no number of music.txt's: the online rooms name a course's track by it).
const std::vector<ModTrack>& modTracks();
inline constexpr const char* kSongFolder = "custom_music";
// How many tracks the game takes: a pause's choice of one is a byte of the replay (sim/pause_choice.h).
inline constexpr std::size_t kMaxModTracks = 190;
int modSongCount();   // the songs among them, which are its last
// Works out how loud to play a song from its bytes, once: up to a second or so, so not on the thread that plays.
void measureSong(const ModTrack& track, std::span<const std::uint8_t> bytes);
// Makes the player's folder for songs in `modsFolder`, with a text that says how to use it, when it is not there. Nothing without a mods folder, or where it cannot be written.
void makeSongFolder(const std::filesystem::path& modsFolder);
inline constexpr std::int32_t kModStreamIdFirst = 0x800;
// The track of a stream entry (id - 1), or null.
const ModTrack* modTrackOfEntry(std::uint32_t entry);
// The bytes of a track's file (read whole; empty when it cannot be read).
std::vector<std::uint8_t> readModTrack(const ModTrack& track);

// M3: the computer cars drawn as mod cars (mods/options.txt `rivals = mix | all | off`; mix when unsaid): 0 off, 1 mix (about half), 2 all.
std::int32_t modRivals();
// Whether the mod cars drive by their own `handling` (mods/options.txt `rr2_handling = on | off`; on when unsaid); off: as their base row's car.
bool modHandlingOn();
// The row of the game's table of car data (top speed, gears, bars; six cars for each of Standard, Extra and Oval) that says what the car `pack` drives as: its handling's class, in the
// column of `row`, its base row's. `row` itself for a car without a handling, for the game's own (null), and with the handlings off.
std::int32_t modSheetRow(const ModCarPack* pack, std::int32_t row);
void setModTopSpeedShare(std::size_t pack, std::size_t column, float share);
// How strongly the controller lets one feel a mod course's rough ground (host/road_rumble.h), in percent (mods/options.txt `road_rumble = off | on | 0..200`; 100 when unsaid).
std::int32_t modRoadRumble();

// The information line's text ids of the mod cars' descriptions: this plus the car's index (ui/menu/kit/info_line.cpp expands them from `modCarText`).
inline constexpr std::uint32_t kModCarTextFirst = 0x7000;
// And of their engines: this plus the car's index.
inline constexpr std::uint32_t kModEngineTextFirst = kModCarTextFirst + 0x200;
static_assert(kMostModCars <= kModEngineTextFirst - kModCarTextFirst);
// The description of the text id `id` (kModCarTextFirst + k) or its engine's (kModEngineTextFirst + k), or null: not a mod car's, or the car has none.
const std::string* modCarText(std::uint32_t id);

core::Outcome<ModCarPack> readModCarPack(const std::filesystem::path& file);
// A body's painted pictures as its maker drew them before any print (`clean.kmb` beside car.kmc of one of the body's packs), by their place among the pack's painted pictures; empty without the file.
// KMB1, the count, and for each: the place, the width, the height, the texels, and the paint mask, a byte a texel padded to 4 bytes.
std::map<std::size_t, ModCarPicture> readCleanBody(const std::filesystem::path& file);

// Reads `mods/cars.txt` under `modsFolder` (the folder beside the exe: one pack folder a line, the order of the menus) and `mods/test_car.txt` (a pack that draws the first
// player's car whatever the menu chose: the M1 hook). A missing file is no mod; a pack that cannot be read is reported on stderr and left out.
void configureModCars(const std::filesystem::path& modsFolder);

// The mod cars (packs); car k is drawn as model kFirstModCarModel + k.
const std::vector<ModCarPack>& modCars();
const ModCarPack* modCar(std::int32_t k);

// The menus' families (mods/cars.txt, a line each: `standard extra oval [after = N] [class = N] [opened_by = CAR] [opened_by_tour = NAME]`, three packs; one name: the same pack for the three): as the game's cars, three rows each, the
// Standard, Extra and Oval classes. Family f stands in the menus as the rows kFirstModCarRow + 3f + column; a row races as the standard pack's base row plus its column (the game's
// Standard, Extra and Oval engines) and is drawn as its column's pack. `after = N`: the family opens once the game's Grand Prix class N (1 to 6) has been won (record.gp_wins).
struct ModFamily {
  std::int32_t packs[3] = {-1, -1, -1};
  std::int32_t after = 0;
  std::int32_t rr2Class = 1;   // `class = N`: the family's RR2 class (1 to 3): a Grand Prix won with a class N car opens the class N + 1 family in its place (mods/progress.txt)
  std::string openedBy;        // `opened_by = CAR`: locked until a Grand Prix is won with that car, in place of the class rule: a car of the game's (`gameCarName`) or a mod car's Standard pack, its paint left out;
                               // `duel` (`kOpenedByDuel`): one of RR2's special cars, an EXTRA car won in the World Tour whose rival it is (`claimDuelWin`)
  std::string openedByTour;    // `opened_by_tour = NAME`, the line's last key (the name has spaces): the World Tour (`Rr2Tour::name`) whose winner is given the car, in place of what `opened_by` says, which holds
  bool byTour = false;         // only when that tour is not raced here (`rr2_tours = off`, a course missing); whether it is (`setOpeningTours`)
};
inline constexpr std::string_view kOpenedByDuel = "duel";
// A line's last word `only_here`: a car the released game does not have. The online rooms neither compare it nor race it (host/online_match.cpp, load/grid_order.cpp), so a PC with it still
// plays with one without. Such lines come last, so that the other cars have the same numbers on both, and their packs are in no other line.

// The mod families' own progression (mods/progress.txt beside the cars, written when it changes), as the game's cars': 0 locked, 1 available (it can be raced in the Grand Prix to win it), 2 won.
// Unsaid: the RR2 class 1 families' Standard rows won (but the `opened_by` ones), the rest locked. A car's paints share it: what one has, all have.
std::int32_t modRowState(std::int32_t row);
// Each career has a progression of its own, with the World Tours it won (rr2_tours.cpp's `useModCareer` changes both): mods/careers/<id>/progress.txt. Career 0 is every save from before that: mods/progress.txt.
std::filesystem::path modCareerFolder(const std::filesystem::path& modsFolder, std::uint32_t career);
void loadModProgress(const std::filesystem::path& folder);   // the progression in that folder from now on, none where it has no file; written there when it changes
// A Grand Prix class won with the mod row `row`: the row won (if it was not), its next class (Standard to Extra, Extra to Oval) available, and the Standard of what the car opens
// available: the cars whose `opened_by` names it, and the family of the next RR2 class in the same place (when that one has no `opened_by`). Saved. Returns the row to show as the new car, or -1.
std::int32_t claimModWin(std::int32_t row);
// A Grand Prix class won with the game's car `row` (0 to 17, any column): the mod cars whose `opened_by` names it are available. Saved when one opened. Returns the row to show as the new car, or -1.
std::int32_t claimGameWin(std::int32_t row);
// The duel against the car `pack` (its Standard pack's name) won: the car is the player's, its Extra and Oval rows won; it has no Standard one. Saved. Returns the row to show as the new car, or -1: it was his already, or is no
// such car.
std::int32_t claimDuelWin(std::string_view pack);
// The World Tours raced here, by name: a family whose `opened_by_tour` is one of them is opened by it alone.
void setOpeningTours(const std::vector<std::string>& tours);
// The World Tour `tour` won: the cars it opens are the player's, their Standard rows won (the Extra opens as ever, with a Grand Prix won in the Standard one). Saved. Returns the row to show as the new car, or -1: none, or
// they were open already.
std::int32_t claimTourWin(std::string_view tour);
std::string tourCarName(std::string_view tour);   // the car the tour's winner is given, as the menus write it; empty: none
// The game's car of a row as `opened_by` names it: fiaro, toreador, solare, fortune, mercurio or eo; empty for any other row.
std::string_view gameCarName(std::int32_t row);
// The maker's name of a mod car (its logo's, or the game's nameplate's maker), for the turntable's heading.
std::string modMakerName(const ModCarPack& pack);
inline constexpr std::int32_t kFirstModCarRow = 0x40;
const std::vector<ModFamily>& modFamilies();
inline bool isModCarRow(std::int32_t row) { return row >= kFirstModCarRow && row < kFirstModCarRow + 3 * static_cast<std::int32_t>(modFamilies().size()); }
inline std::int32_t modFamilyOfRow(std::int32_t row) { return isModCarRow(row) ? (row - kFirstModCarRow) / 3 : -1; }
inline std::int32_t modColumnOfRow(std::int32_t row) { return isModCarRow(row) ? (row - kFirstModCarRow) % 3 : -1; }
inline std::int32_t modRowOf(std::int32_t family, std::int32_t column) { return kFirstModCarRow + 3 * family + column; }
std::int32_t modPackOfRow(std::int32_t row);           // the pack a row is drawn as, or -1
const ModCarPack* modCarOfRow(std::int32_t row);

// The paints: families whose Standard packs are named alike but for a last `_s`, `_r` or `_z` are one car in three paints. The menus list the car once and change its paint in place; the paints share their
// progression (`modRowState`) and their engine's power. A row still names a family, so it says the paint too.
std::int32_t modModelRow(std::int32_t row);                 // the row of the car's first paint in the same column, which stands for the car whatever its paint; any other row is itself
std::vector<std::int32_t> modPaintRows(std::int32_t row);   // the car's rows in the same column, a paint each, in the order of mods/cars.txt; any other row alone
std::int32_t modPaintRow(std::int32_t row);                 // the car in the paint last picked; any other row is itself
void pickModPaint(std::int32_t row);                        // the car of `row` wears `row`'s paint from now on
void saveModPaints();                                       // keeps the picks in mods/progress.txt, when one has changed
std::int32_t modBaseRowOfRow(std::int32_t row);        // the game's row it races as, or -1

// The row the menus' car select chose for the first player (a mod row), or -1. Kept beside the record, not in it: the record's `selected_car` holds the row's base row, so every
// rule of the game that reads it sees a car of the game; the race draws the row's pack over it.
void setChosenModRow(std::int32_t row);
std::int32_t chosenModRow();
std::int32_t chosenModCar();   // the chosen row's pack, or -1

// The mod car the first player's car is drawn with by `mods/test_car.txt` (its number in `modCars`), or -1.
std::int32_t testModCarIndex();
const ModCarPack* testModCar();

// The pack of a mod car's model number, or null.
const ModCarPack* modCarOfModel(std::int32_t model);
// How far below its place the car of a model is drawn, in the meshes' units (`ModCarPack::lower`; 0: a car of the game's), and its matrix so lowered.
float modLowerOf(std::int32_t model);
core::Mat4 modLowered(core::Mat4 pose, float lower);
// The model a mod car's model number stands for in the game's tables (its pack's base model); any other model is itself.
std::int32_t baseModelOf(std::int32_t model);
inline bool isModCarModel(std::int32_t model) { return model >= kFirstModCarModel; }

}  // namespace kamata::assets
