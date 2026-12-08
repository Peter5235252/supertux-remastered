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

#include <vector>

/** Pure helpers behind the Accessibility options (values, validation, timing).
 *  The settings themselves live in Config (gameconfig.hpp). */
namespace accessibility {

/** Allowed UI text scale values in percent. */
const std::vector<int>& text_scale_values();
/** Allowed assist game speeds in percent. */
const std::vector<int>& game_speed_values();

/** Snap an arbitrary stored value to the nearest allowed one. */
int sanitize_text_scale(int percent);
int sanitize_game_speed(int percent);

/** Simulation speed factor for the assist game speed: 100 -> 1.0, 50 -> 0.5. */
float game_speed_factor(int percent);

/** Font point size after applying the text scale (never below 1). */
int scaled_font_size(int base_size, int scale_percent);

/** Seconds a hit absorbed by the assist hit buffer takes to recharge. */
constexpr float HIT_BUFFER_RECHARGE_TIME = 8.0f;

/** On/off state of a blinking effect.
 *  Normally toggles every half_period seconds; with reduced flashes it never
 *  toggles faster than 2.5 times per second (WCAG 2.3.1 allows at most 3
 *  flashes per second). Returns true for the "hidden" half of the cycle. */
bool blink_off_phase(float time, float half_period, bool reduce_flashes);

} // namespace accessibility
