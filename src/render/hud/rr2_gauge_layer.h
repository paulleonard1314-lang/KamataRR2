#pragma once
#include "assets/hud/hud_art.h"
#include "render/frontend/layer2d.h"
#include "view/view_facts.h"

namespace kamata::render::hud {
void appendRr2Gauge(Layer2d& layer,const assets::HudArt& art,const view::HudFacts& hud,float width);
}

