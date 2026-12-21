#include "rr2_hud.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace rr2hud {
namespace {
enum class Mode { None, Needle, Bar, Ring, RingNeedle };
struct Layout {
  const char* name; Mode mode;
  float pivot[2], length, angles[2];
  float bar[4], ring[6], speed[4], gear[4], maxRpm;
};
const Layout layouts[] = {
  {"fiera",Mode::Needle,{64,65},48,{-65,180},{0,0,0,0},{0,0,0,0,0,0},{58,101,35,18},{58,41,13,18},10000},
  {"prophetie",Mode::Needle,{64,91},48,{-8,185},{0,0,0,0},{0,0,0,0,0,0},{64,105,42,18},{22,106,13,16},9000},
  {"bayonet",Mode::Bar,{0,0},0,{0,0},{1,65,126,29},{0,0,0,0,0,0},{40,110,36,16},{98,109,14,17},8000},
  {"abeille",Mode::Needle,{75,78},42,{-45,180},{0,0,0,0},{0,0,0,0,0,0},{47,107,59,17},{67,81,15,23},9000},
  {"esperanza",Mode::Ring,{0,0},0,{0,0},{0,0,0,0},{64,73,36,44,90,340},{49,65,30,15},{14,109,15,17},9000},
  {"bisonte",Mode::Needle,{65,77},42,{-43,180},{0,0,0,0},{0,0,0,0,0,0},{50,92,57,15},{93,108,14,12},11000},
  {"fatalita",Mode::Bar,{0,0},0,{0,0},{12,72,111,49},{0,0,0,0,0,0},{71,104,34,16},{106,103,13,16},10000},
  {"eo",Mode::Needle,{64,96},45,{-5,185},{0,0,0,0},{0,0,0,0,0,0},{9,101,58,22},{98,112,14,12},9000},
  {"raggio",Mode::RingNeedle,{64,69},48,{90,335},{0,0,0,0},{0,0,0,0,0,0},{76,94,38,17},{106,73,12,16},11000},
  {"hijack",Mode::Needle,{64,73},43,{-10,185},{0,0,0,0},{0,0,0,0,0,0},{38,99,49,16},{0,0,0,0},9000},
  {"wild_gang",Mode::Needle,{64,100},38,{-10,180},{0,0,0,0},{0,0,0,0,0,0},{50,111,34,13},{0,0,0,0},12000},
  {"angelus",Mode::Needle,{49,76},48,{-65,180},{0,0,0,0},{0,0,0,0,0,0},{79,108,35,17},{0,0,0,0},15000},
  {"crinale",Mode::Ring,{0,0},0,{0,0},{0,0,0,0},{64,75,42,54,90,355},{45,86,36,15},{0,0,0,0},10000},
  {"angelus_kid",Mode::Needle,{63,81},42,{-58,135},{0,0,0,0},{0,0,0,0,0,0},{37,104,51,15},{84,66,24,12},10000},
  {"crinale_kid",Mode::Needle,{69,63},40,{-45,190},{0,0,0,0},{0,0,0,0,0,0},{24,43,27,13},{17,65,31,15},10000},
  {"pac_man",Mode::None,{0,0},0,{0,0},{0,0,0,0},{0,0,0,0,0,0},{17,105,60,18},{0,0,0,0},10000},
  {"yamasa_raggio",Mode::RingNeedle,{64,69},48,{90,335},{0,0,0,0},{0,0,0,0,0,0},{76,94,38,17},{106,73,12,16},11000},
};
constexpr float radians(float degrees) { return degrees * 0.017453292519943295f; }
const Layout* find(std::string_view name) {
  for (const auto& l : layouts) {
    std::string_view base(l.name);
    if (name == base || (name.size()==base.size()+2 &&
        name.substr(0,base.size())==base &&
        (name.substr(base.size())=="_0" || name.substr(base.size())=="_1"))) return &l;
  }
  return nullptr;
}
Rect box(const float* a) { return {a[0],a[1],a[2],a[3]}; }
void texture(std::vector<Draw>& out, Texture tex, Rect dst, Rect uv,
             float px=0, float py=0, float angle=0) {
  Draw d; d.texture=tex; d.dst=dst; d.uv=uv;
  d.pivotX=px; d.pivotY=py; d.rotation=angle; out.push_back(d);
}
void digits(std::vector<Draw>& out, int value, const float* boxData, int count) {
  Rect b=box(boxData); if (b.w<=0 || b.h<=0) return;
  value=std::max(0,value);
  for (int i=count-1;i>=0;--i) {
    int digit=value%10; value/=10;
    float w=b.w/static_cast<float>(count);
    texture(out,Texture::Digits,{b.x+i*w,b.y,w,b.h},{0,digit/10.0f,1,0.1f});
  }
}
}
std::vector<Draw> build(std::string_view car,float rpm,int speed,int gear,float needleAspect,int manual,bool hasShift,bool smallGear) {
  std::vector<Draw> out;
  const Layout* l=find(car); if (!l) return out;
  texture(out,Texture::Face,{0,0,128,128},{0,0,1,1});
  const std::string_view family(l->name);
  const bool bisonte=family=="bisonte";
  const bool raggio=family=="raggio" || family=="yamasa_raggio";
  const bool bayonet=family=="bayonet", fatalita=family=="fatalita", esperanza=family=="esperanza";
  // Sprite positions measured against the supplied RR2 gameplay frames.
  struct Readout { float x,y,sx,sy,pitch; };
  Readout readout{};
  if(bisonte) readout={50.9f,96.7f,1.01f,0.99f,10.0f};
  else if(raggio) readout={71.2f,93.3f,1.11f,1.05f,9.97f};
  else if(bayonet) readout={39.9f,108.9f,1.0f,0.98f,9.98f};
  else if(fatalita) readout={69.64f,102.57f,0.95f,0.99f,9.89f};
  else if(esperanza) readout={46.0f,62.91f,0.99f,1.0f,10.0f};
  float maxRpm=car=="raggio_0" ? 9000.0f : l->maxRpm;
  float f=std::clamp(rpm/maxRpm,0.0f,1.0f);
  if(l->mode==Mode::RingNeedle && needleAspect>0) {
    // m_1 points left. Its hub is near the right end of the 64x8 sheet.
    float angle=radians(l->angles[0]+(l->angles[1]-l->angles[0])*f-180.0f);
    texture(out,Texture::Needle,{-52,-4,64,8},{0,0,1,1},64,69,angle);
  }
  if(hasShift) {
    Rect label{};
    if(bisonte) label={99.2f,95.7f,15.9f,7.8f};
    else if(raggio) label={56.27f,38.04f,18.4f,9.28f};
    else if(bayonet) label={111.0f,116.03f,14.08f,7.68f};
    else if(esperanza) label={102.06f,111.93f,15.84f,7.44f};
    if(label.w>0) texture(out,Texture::Shift,label,{manual ? 0.0f : 0.5f,0,0.5f,1});
  }
  if (l->mode==Mode::Bar && f<1) {
    Draw d; d.kind=Kind::DarkRect; d.dst=box(l->bar);
    d.dst.x+=d.dst.w*f; d.dst.w*=1-f; out.push_back(d);
  }
  if (l->mode==Mode::Ring && f<1) {
    Draw d; d.kind=Kind::DarkRing; const float* r=l->ring;
    d.dst.x=r[0]; d.dst.y=r[1]; d.inner=r[2]; d.outer=r[3];
    d.start=radians(r[4]+(r[5]-r[4])*f); d.end=radians(r[5]); out.push_back(d);
  }
  if(bisonte && needleAspect>0) {
    float angle=radians(-43.0f+223.0f*f);
    texture(out,Texture::Needle,{-54.93f,-3.72f,59.58f,7.45f},{0,0,1,1},53.0f,73.6f,angle);
  }
  if (l->mode==Mode::Needle && !bisonte && needleAspect>0) {
    float w=l->length/0.81f,h=w/needleAspect;
    float angle=radians(l->angles[0]+(l->angles[1]-l->angles[0])*f);
    texture(out,Texture::Needle,{-w*.81f,-h/2,w,h},{0,0,1,1},
            l->pivot[0],l->pivot[1],angle);
    // Needle dst is relative to the pivot when rotation is applied.
  }
  if(readout.sx>0) {
    int value=std::clamp(speed,0,999);
    for(int i=2;i>=0;--i) {
      int digit=value%10; value/=10;
      texture(out,Texture::Digits,{readout.x+i*readout.pitch,readout.y,16*readout.sx,16*readout.sy},
              {0,digit/10.0f,1,0.1f});
    }
  } else digits(out,std::min(speed,999),l->speed,3);
  if(bisonte && smallGear) {
    int g=std::clamp(gear,1,6);
    texture(out,Texture::Gear,{110.168f,81.978f,7.824f,7.768f},{0,g/7.0f,1,1.0f/7.0f});
  } else if(fatalita && smallGear) {
    int g=std::clamp(gear,1,6);
    texture(out,Texture::Gear,{114.222f,88.702f,7.592f,7.936f},{0,g/7.0f,1,1.0f/7.0f});
  } else if(bayonet) {
    int g=std::clamp(gear,0,9);
    texture(out,Texture::Digits,{96.92f,108.92f,16.16f,15.52f},{0,g/10.0f,1,0.1f});
  } else if(esperanza) {
    int g=std::clamp(gear,0,9);
    texture(out,Texture::Digits,{10.81f,106.73f,16,15.84f},{0,g/10.0f,1,0.1f});
  } else digits(out,std::min(gear,9),l->gear,1);
  return out;
}
}

