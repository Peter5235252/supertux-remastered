//  SuperTux
//  Copyright (C) 2026 SuperTux Remastered contributors
//
//  This program is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, either version 3 of the License, or
//  (at your option) any later version.
//
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
//  along with this program.  If not, see <http://www.gnu.org/licenses/>.

#pragma once

#include <string>

#include "math/rectf.hpp"
#include "math/vector.hpp"
#include "video/color.hpp"
#include "video/font.hpp"
#include "video/font_ptr.hpp"

class DrawingContext;

/** Text drawing for the in-game HUD (coin counter, time, stats, world map
 *  status line). With the "High Contrast HUD" option on, the text gets a
 *  solid dark rounded backing and a thick black outline; otherwise this is
 *  exactly DrawingContext::color().draw_text(). */
namespace hud {

/** Draws `text` like Canvas::draw_text(); `extra` is added to the backing
 *  rectangle (use it to cover an icon next to the text). */
Rectf draw_text(DrawingContext& context, const FontPtr& font, const std::string& text,
                const Vector& pos, FontAlignment alignment, int layer, const Color& color,
                const Rectf& extra = Rectf());

/** Draws only the dark backing (no-op unless High Contrast HUD is on). */
void draw_backing(DrawingContext& context, const Rectf& rect, int layer);

/** Rectangle that `draw_text` covers for the given arguments. */
Rectf text_rect(const FontPtr& font, const std::string& text, const Vector& pos, FontAlignment alignment);

} // namespace hud
