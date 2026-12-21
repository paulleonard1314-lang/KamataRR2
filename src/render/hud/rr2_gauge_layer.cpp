#include "render/hud/rr2_gauge_layer.h"
#include "render/hud/rr2_hud.h"
#include "render/hud/hud_layer.h"
#include "core/trig.h"
#include <algorithm>
#include <cmath>

namespace kamata::render::hud {
namespace {
constexpr Rgba shade{0.08f,0.08f,0.08f,0.8f};
void ring(Layer2d& layer,const rr2hud::Draw& d,float x,float y,float scale,TextureId face) {
  constexpr int steps=48;
  const float cx=x+d.dst.x*scale,cy=y+d.dst.y*scale;
  const auto point=[&](float radius,float a) {
    return std::array<float,2>{cx+radius*scale*core::gameCos(a),cy+radius*scale*core::gameSin(a)};
  };
  for(int i=0;i<steps;++i) {
    float a=d.start+(d.end-d.start)*float(i)/steps,b=d.start+(d.end-d.start)*float(i+1)/steps;
    auto p=point(d.inner,a),q=point(d.outer,a),r=point(d.outer,b),s=point(d.inner,b);
    Triangle2d t; t.colour0=t.colour1=t.colour2=shade; t.blend=Blend2d::Alpha;
    t.texture=face;t.filter=Filter2d::Point;
    const auto uv=[&](const std::array<float,2>& v) {
      return std::array<float,2>{(v[0]-x)/(128*scale),(v[1]-y)/(128*scale)};
    };
    const auto pu=uv(p),qu=uv(q),ru=uv(r),su=uv(s);
    t.u0=pu[0];t.v0=pu[1];t.u1=qu[0];t.v1=qu[1];t.u2=ru[0];t.v2=ru[1];
    t.quadsBefore=static_cast<std::uint32_t>(layer.quads.size());
    t.x0=p[0];t.y0=p[1];t.x1=q[0];t.y1=q[1];t.x2=r[0];t.y2=r[1];
    layer.triangles.push_back(t);
    t.x1=r[0];t.y1=r[1];t.x2=s[0];t.y2=s[1];
    t.u1=ru[0];t.v1=ru[1];t.u2=su[0];t.v2=su[1];layer.triangles.push_back(t);
  }
}
}
void appendRr2Gauge(Layer2d& layer,const assets::HudArt& art,const view::HudFacts& hud,float width) {
  if(art.rr2Normal<0 || hud.raceMode==core::RaceMode::TwoPlayers) return;
  const auto& needle=art.sheets[static_cast<std::size_t>(art.rr2Needle)];
  const float aspect=float(needle.width)/float(needle.height);
  const int speed=art.rr2Mph ? int(float(hud.shownSpeed)*0.621371f) : hud.shownSpeed;
  const auto body=std::string_view(art.rr2Body);
  const bool measured=body.starts_with("bisonte_") || body.starts_with("raggio_") ||
      body=="yamasa_raggio" || body.starts_with("bayonet_") ||
      body.starts_with("fatalita_") || body.starts_with("esperanza_");
  bool smallGear=false;
  if(art.rr2Shift>=0 && static_cast<std::size_t>(art.rr2Shift+1)<art.sheets.size()) {
    const auto& g=art.sheets[static_cast<std::size_t>(art.rr2Shift+1)];
    smallGear=g.width==8 && g.height==56;
  }
  auto commands=rr2hud::build(art.rr2Body,float(hud.revs),speed,hud.gear,aspect,hud.manual,art.rr2Shift>=0,smallGear);
  // Frame transform measured from the supplied 1920x1080 RR2 captures.
  const float scale=measured ? 512.0f*448.0f/(1080.0f*128.0f) : 1.25f;
  const float x=measured ? width-128.0f*scale : width-168.0f;
  const float y=measured ? 571.0f*448.0f/1080.0f : 280.0f;
  const auto face=hudTextureId(static_cast<std::size_t>(hud.lit ? art.rr2Lit : art.rr2Normal));
  for(const auto& d:commands) {
    if(d.kind==rr2hud::Kind::DarkRing) {ring(layer,d,x,y,scale,face);continue;}
    Quad2d q;
    float dx=d.dst.x,dy=d.dst.y;
    if(d.kind==rr2hud::Kind::Texture && d.texture==rr2hud::Texture::Needle) {
      dx+=d.pivotX;dy+=d.pivotY;
      q.pivotX=x+d.pivotX*scale;q.pivotY=y+d.pivotY*scale;q.angle=d.rotation;
    }
    q.x=x+dx*scale;q.y=y+dy*scale;q.width=d.dst.w*scale;q.height=d.dst.h*scale;
    if(d.kind==rr2hud::Kind::DarkRect) {
      q.colour=shade;q.texture=face;q.filter=Filter2d::Point;
      q.u0=d.dst.x/128;q.v0=d.dst.y/128;
      q.u1=(d.dst.x+d.dst.w)/128;q.v1=(d.dst.y+d.dst.h)/128;
    }
    else {
      const auto index=d.texture==rr2hud::Texture::Face ? (hud.lit ? art.rr2Lit : art.rr2Normal)
                       : d.texture==rr2hud::Texture::Needle ? art.rr2Needle
                       : d.texture==rr2hud::Texture::Shift ? art.rr2Shift
                       : d.texture==rr2hud::Texture::Gear ? art.rr2Shift+1 : art.rr2Digits;
      q.texture=hudTextureId(static_cast<std::size_t>(index));
      q.u0=d.uv.x;q.v0=d.uv.y;q.u1=d.uv.x+d.uv.w;q.v1=d.uv.y+d.uv.h;
      q.filter=Filter2d::Point;
    }
    layer.quads.push_back(q);
  }
  std::stable_sort(layer.triangles.begin(),layer.triangles.end(),
    [](const Triangle2d& a,const Triangle2d& b){return a.quadsBefore<b.quadsBefore;});
}
}

