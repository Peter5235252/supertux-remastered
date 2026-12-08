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

#include "supertux/captions.hpp"

#include <algorithm>

#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/resources.hpp"
#include "util/gettext.hpp"
#include "video/color.hpp"
#include "video/drawing_context.hpp"

namespace Captions {

namespace {

std::string s_text;
float s_end_time = 0.0f;

} // namespace

std::optional<Caption>
find(const std::string& sound_file)
{
  // The clips are sung or spoken in a made-up language of squeaks and rap,
  // so the captions describe what is heard instead of quoting it. Durations
  // are the clip lengths (see data/levels/world1/intro.nut).
  if (sound_file == "speech/tux_hello.ogg")
    return Caption{_("[Tux says hello]"), 3.1f};
  if (sound_file == "speech/penny_runt_01.ogg")
    return Caption{_("[Penny answers]"), 1.2f};
  if (sound_file == "speech/tux_murp_01.ogg")
    return Caption{_("[Tux murmurs]"), 1.5f};
  if (sound_file == "speech/tux_rap.ogg")
    return Caption{_("[Tux raps to the music]"), 24.6f};
  if (sound_file == "speech/tux_upset.ogg")
    return Caption{_("[Tux grumbles, upset]"), 11.0f};
  return std::nullopt;
}

void
on_sound_played(const std::string& sound_file, float now)
{
  if (!g_config || !g_config->captions)
    return;
  auto caption = find(sound_file);
  if (!caption)
    return;
  s_text = caption->text;
  s_end_time = now + caption->duration;
}

const std::string&
current_text(float now)
{
  static const std::string empty;
  return now < s_end_time ? s_text : empty;
}

void
clear()
{
  s_text.clear();
  s_end_time = 0.0f;
}

void
draw(DrawingContext& context, float now)
{
  if (!g_config || !g_config->captions)
    return;
  const std::string& text = current_text(now);
  if (text.empty())
    return;

  const FontPtr& font = Resources::normal_font;
  const float max_width = static_cast<float>(context.get_width()) * 0.8f;
  // Wrap long captions onto further lines.
  std::string shown;
  std::string rest = text;
  while (!rest.empty())
  {
    std::string overflow;
    std::string line = font->wrap_to_width(rest, max_width, &overflow);
    shown += (shown.empty() ? "" : "\n") + line;
    if (overflow.empty() || overflow == rest)
      break;
    rest = overflow;
  }
  if (shown.empty())
    shown = text;

  const float width = font->get_text_width(shown);
  const float height = font->get_text_height(shown);
  const float cx = static_cast<float>(context.get_width()) / 2.0f;
  const float bottom = static_cast<float>(context.get_height()) - 28.0f;
  const float pad = 8.0f;
  Rectf box(cx - width / 2.0f - pad, bottom - height - pad,
            cx + width / 2.0f + pad, bottom + pad);
  context.color().draw_filled_rect(box, Color(0.0f, 0.0f, 0.0f, 0.75f), 6.0f, LAYER_GUI + 20);
  context.color().draw_text(font, shown, Vector(cx, bottom - height), ALIGN_CENTER,
                            LAYER_GUI + 21, Color(1.0f, 1.0f, 1.0f));
}

} // namespace Captions
