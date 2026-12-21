#pragma once
#include <string_view>
#include <vector>

namespace rr2hud {
enum class Kind { Texture, DarkRect, DarkRing };
enum class Texture { Face, Needle, Digits, Shift, Gear };
struct Rect { float x=0, y=0, w=0, h=0; };
// Coordinates use the original 128 x 128 face texture space.
// Texture UVs are normalized. Rotate a texture around pivotX/pivotY in radians.
// DarkRing uses x/y as center, inner/outer radii and clockwise angles in radians.
// DarkRect and DarkRing use RGBA (12,16,24,192).
struct Draw {
  Kind kind=Kind::Texture;
  Texture texture=Texture::Face;
  Rect dst{}, uv{};
  float pivotX=0, pivotY=0, rotation=0;
  float inner=0, outer=0, start=0, end=0;
};
// car is the RR2 body name, e.g. "bayonet_0" or "fiera_1".
// needleAspect is the width/height of m_1. The caller selects the face texture
// (m_6/m_7 and MPH variants) and binds m_0 and m_1 for the same body.
std::vector<Draw> build(std::string_view car, float rpm, int speed, int gear,
                        float needleAspect=8.0f, int manual=0, bool hasShift=false, bool smallGear=false);
}

