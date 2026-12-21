#include "assets/hud/rr2_hud_assets.h"
#include "assets/hud/hud_art.h"
#include "assets/mod_car.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace kamata::assets {
namespace {
constexpr std::array<std::string_view,26> bodies={"fiera_0","prophetie_0","bayonet_0","abeille_0","esperanza_0","bisonte_0","fatalita_0","eo_0","raggio_0","fiera_1","prophetie_1","bayonet_1","abeille_1","esperanza_1","bisonte_1","fatalita_1","eo_1","raggio_1","hijack","wild_gang","angelus","crinale","angelus_kid","crinale_kid","pac_man","yamasa_raggio"};
std::uint32_t word(const unsigned char* p) {
  return std::uint32_t(p[0]) | (std::uint32_t(p[1])<<8) |
         (std::uint32_t(p[2])<<16) | (std::uint32_t(p[3])<<24);
}
bool readSheet(std::ifstream& f,RgbaSheet& sheet) {
  unsigned char h[12]{};
  if(!f.read(reinterpret_cast<char*>(h),12) || h[0]!='R' || h[1]!='2' || h[2]!='T' || h[3]!='X') return false;
  sheet.width=word(h+4);sheet.height=word(h+8);
  if(!sheet.width || !sheet.height || sheet.width>512 || sheet.height>512) return false;
  sheet.rgba.resize(std::size_t(sheet.width)*sheet.height*4);
  return bool(f.read(reinterpret_cast<char*>(sheet.rgba.data()),static_cast<std::streamsize>(sheet.rgba.size())));
}
}
void loadRr2Hud(HudArt& art,const ModCarPack* car) {
  if(!car) return;
  std::string body=car->name;
  if(body.size()>2 && body[body.size()-2]=='_' &&
     std::string_view("srzx").find(body.back())!=std::string_view::npos) body.resize(body.size()-2);
  if(std::find(bodies.begin(),bodies.end(),body)==bodies.end()) return;
  // folder is mods/cars/<pack>; shared gauge files live in mods/rr2_hud.
  const auto path=car->folder.parent_path().parent_path()/"rr2_hud_v3"/(body+".r2h");
  std::ifstream f(path,std::ios::binary);
  char magic[4]{};
  if(!f.read(magic,4) || std::string_view(magic,4)!="R2HD") return;
  std::array<RgbaSheet,4> sheets;
  for(auto& sheet:sheets) if(!readSheet(f,sheet)) return;
  if(sheets[0].width!=128 || sheets[0].height!=128 ||
     sheets[1].width!=128 || sheets[1].height!=128 || sheets[2].height%10!=0) return;
  const auto first=static_cast<std::int32_t>(art.sheets.size());
  for(auto& sheet:sheets) art.sheets.push_back(std::move(sheet));
  art.rr2Normal=first;art.rr2Lit=first+1;art.rr2Digits=first+2;art.rr2Needle=first+3;
  art.rr2Body=body;art.rr2Mph=false;
  // Optional fifth sheet contains the original MT/AT labels.
  if(f.peek()!=std::char_traits<char>::eof()) {
    RgbaSheet shift;
    if(readSheet(f,shift) && shift.width==32 && shift.height==8) {
      art.rr2Shift=static_cast<std::int32_t>(art.sheets.size());
      art.sheets.push_back(std::move(shift));
      // Where present, the next sheet contains the separate gear numerals.
      RgbaSheet gears;
      if(f.peek()!=std::char_traits<char>::eof() && readSheet(f,gears))
        art.sheets.push_back(std::move(gears));
    }
  }
}
}

