// Shared by the HDR passes' C++ and their HLSL (RR2 project): where things are in the passes' descriptor sets, and the flags. Macros only, so both languages can include it.
#pragma once

#define HDR_GLOW_LEVELS 5        // the glow's pictures: half the picture's size, then half of the one before

// The picture's set: the two pictures the resolve may give, the HUD, then the glow's levels.
#define HDR_SLOT_PICTURE 0
#define HDR_SLOT_HUD 2
#define HDR_SLOT_GLOW 3

// The picture word: the low byte says which of the two; the flag reads it left to right reversed.
#define HDR_PICTURE_MASK 0xFFu
#define HDR_FLAG_MIRRORED 0x100u

// The display's set: the finished picture (RGBA8, as every pass draws it) and the light the display adds to it.
#define HDR_SLOT_FINISHED 0
#define HDR_SLOT_LIGHT 1
