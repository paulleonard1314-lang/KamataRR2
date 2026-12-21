#pragma once
// RR2 project (not part of the original game): the engine a mod car shows on the car select's colour and gearbox pages and on the status report's turntable, in place of its base car's:
// `mods/engine_models/<name>.kem`, made in Blender (tools/rr2_engines). A car.txt names it: `engine_model = fiera_0`.
//
// The file (little endian): 'KEM1'; u32 the picture's width and height (one picture for the whole engine); u32 the bytes of its texels, which follow as the chunks of a QOI picture (no header
// and no end marker); u32 the parts; then each part: u32 the strength its environment pass adds the map at (0 to 0x80), u32 vertices, u32 indices, the vertices (position, normal, texture coordinate:
// eight f32, in the game's axes and units: x right, y down, +z the engine's front, a menu engine's box about 130 by 110 by 160) and the indices (u32, three to a triangle).
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

#include "assets/render_assets.h"
#include "core/outcome.h"

namespace kamata::assets {

// The engine numbers the menus' requests name the mod engine models by: past every engine of the game (0 to 42). Engine model k is kFirstModMenuEngine + k.
inline constexpr std::uint32_t kFirstModMenuEngine = 0x100;

// Lifts a KEM1 file as the model the menus' sets hold (`liftMenuEngine`'s, `base` still `Unset`). Fails, naming what is wrong.
core::Outcome<RenderMenuModel> readModEngineModel(std::span<const std::uint8_t> file);

// The engine model `name` of `mods/engine_models`, read and checked once: its index, or -1 with the reason on stderr (the car then keeps its base car's engine).
std::int32_t loadModEngineModel(const std::filesystem::path& modsFolder, const std::string& name);
void clearModEngineModels();

// The model a menu engine's number names (kFirstModMenuEngine + k), lifted anew. Fails for a number that names none.
core::Outcome<RenderMenuModel> modMenuEngine(std::uint32_t engine);

// The menu engine's number of the mod car row `row`, or `otherwise`: a row of the game's, or a car without a model of its own.
std::uint32_t modMenuEngineOfRow(std::int32_t row, std::uint32_t otherwise);

}  // namespace kamata::assets
