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

#include "supertux/accessibility.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace accessibility {

const std::vector<int>&
text_scale_values()
{
  static const std::vector<int> values = {100, 125, 150};
  return values;
}

const std::vector<int>&
game_speed_values()
{
  static const std::vector<int> values = {100, 90, 75, 50};
  return values;
}

static int
snap(int percent, const std::vector<int>& values)
{
  int best = values.front();
  for (int v : values)
  {
    if (std::abs(v - percent) < std::abs(best - percent))
      best = v;
  }
  return best;
}

int
sanitize_text_scale(int percent)
{
  return snap(percent, text_scale_values());
}

int
sanitize_game_speed(int percent)
{
  return snap(percent, game_speed_values());
}

float
game_speed_factor(int percent)
{
  return static_cast<float>(sanitize_game_speed(percent)) / 100.0f;
}

int
scaled_font_size(int base_size, int scale_percent)
{
  return std::max(1, static_cast<int>(std::lround(static_cast<double>(base_size) *
                                                  sanitize_text_scale(scale_percent) / 100.0)));
}

bool
blink_off_phase(float time, float half_period, bool reduce_flashes)
{
  constexpr float MIN_HALF_PERIOD = 0.2f; // 2.5 flashes per second
  if (reduce_flashes)
    half_period = std::max(half_period, MIN_HALF_PERIOD);
  return static_cast<size_t>(time / half_period) % 2 != 0;
}

} // namespace accessibility
