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

#include "supertux/hud_text.hpp"

#include <algorithm>

#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "video/drawing_context.hpp"

namespace hud {

namespace {
constexpr float BACKING_PADDING = 6.0f;
constexpr float OUTLINE = 2.0f;
}

Rectf
text_rect(const FontPtr& font, const std::string& text, const Vector& pos, FontAlignment alignment)
{
  const float width = font->get_text_width(text);
  const float height = font->get_text_height(text);
  float left = pos.x;
  if (alignment == ALIGN_CENTER)
    left -= width / 2.0f;
  else if (alignment == ALIGN_RIGHT)
    left -= width;
  return Rectf(left, pos.y, left + width, pos.y + height);
}

void
draw_backing(DrawingContext& context, const Rectf& rect, int layer)
{
  if (!g_config || !g_config->high_contrast_hud)
    return;
  context.color().draw_filled_rect(rect.grown(BACKING_PADDING), Color(0.0f, 0.0f, 0.0f, 0.88f),
                                   8.0f, layer - 1);
}

Rectf
draw_text(DrawingContext& context, const FontPtr& font, const std::string& text,
          const Vector& pos, FontAlignment alignment, int layer, const Color& color,
          const Rectf& extra)
{
  if (g_config && g_config->high_contrast_hud && !text.empty())
  {
    Rectf box = text_rect(font, text, pos, alignment);
    if (extra.get_width() > 0.0f && extra.get_height() > 0.0f)
    {
      box = Rectf(std::min(box.get_left(), extra.get_left()), std::min(box.get_top(), extra.get_top()),
                  std::max(box.get_right(), extra.get_right()), std::max(box.get_bottom(), extra.get_bottom()));
    }
    draw_backing(context, box, layer);

    // Thick black outline: eight offset copies underneath the text.
    static const Vector offsets[] = {
      {-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
    for (const Vector& o : offsets)
      context.color().draw_text(font, text, pos + o * OUTLINE, alignment, layer, Color(0.0f, 0.0f, 0.0f));
  }
  return context.color().draw_text(font, text, pos, alignment, layer, color);
}

} // namespace hud
