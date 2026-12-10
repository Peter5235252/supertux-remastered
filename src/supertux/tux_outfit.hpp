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

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "supertux/achievements.hpp"
#include "video/recolor.hpp"

class ReaderCollection;
class Writer;

/** What Tux wears: a Santa hat and a body color. Purely cosmetic; nothing here touches gameplay.
 *
 *  The pure parts (the hat setting, the season check, the color palette and its unlock rules,
 *  the config reading and writing) have no game state, so they are unit-tested. The choice is
 *  stored per profile in the config file, in a `(wardrobe ...)` section next to
 *  `(achievements ...)` and `(museum ...)` (`Config::outfit`).
 *
 *  Colors are applied by `Recolor` (video/recolor.hpp): only the dark body is recolored, so the
 *  belly, eyes, beak and feet keep their own colors. Unlocks come from achievements. */
namespace outfit {

// ---- the Santa hat ----

/** "Auto" wears the hat during the Christmas season, "Always" and "Never" ignore the date. */
enum class HatSetting { AUTO, ALWAYS, NEVER };
constexpr int HAT_SETTING_COUNT = 3;

/** Stable key used in the config file: "auto", "always" or "never". */
const char* hat_key(HatSetting setting);
/** Unknown text gives nullopt. */
std::optional<HatSetting> hat_from_key(const std::string& key);
/** Unknown text gives the default, Auto. */
HatSetting hat_from_key_or_default(const std::string& key);

/** The Christmas season: December 6th to 31st, the same window the title screen uses for its
 *  Santa hat. `month` counts from 0 (January) and `mday` from 1, like `std::tm`. */
bool is_santa_season(int month, int mday);
/** Whether Tux wears the hat: Always, Never, or the season (`season`) for Auto. */
bool hat_worn(HatSetting setting, bool season);

// ---- the colors ----

struct ColorDef
{
  const char* key;                       //< stable key in the config file
  Recolor recolor;                       //< what it does to the sprite (identity for Classic)
  std::optional<achievements::Id> unlock; //< nullopt: available from the start
};

/** The palette in display order; the first entry is Classic. */
const std::vector<ColorDef>& colors();
const ColorDef* find_color(const std::string& key);
constexpr const char* DEFAULT_COLOR = "classic";

/** Translated texts. */
std::string color_name(const ColorDef& color);
std::string color_quip(const ColorDef& color);
/** The nudge shown while a color is locked (the hint of the achievement that unlocks it). */
std::string color_unlock_hint(const ColorDef& color);

/** Pure unlock rule: available from the start, or once its achievement (a key from
 *  `achievements::key`) is in `unlocked_achievements`; developer mode opens everything. */
bool is_color_unlocked(const ColorDef& color, const std::set<std::string>& unlocked_achievements, bool developer_mode);
/** The color to really use for a stored choice: the choice if it is known and unlocked, else Classic. */
const ColorDef& usable_color(const std::string& chosen, const std::set<std::string>& unlocked_achievements, bool developer_mode);
int unlocked_color_count(const std::set<std::string>& unlocked_achievements, bool developer_mode);

// ---- storage ----

struct Choice
{
  std::string hat = "auto";
  std::string color = DEFAULT_COLOR;

  bool is_default() const { return hat == "auto" && color == DEFAULT_COLOR; }
};
/** Keyed by the profile number (Config::profile). */
using Store = std::map<int, Choice>;

void read_store(const ReaderCollection& section, Store& store);
/** Profiles on the default look are left out, so an untouched config stays free of this section. */
void write_store(Writer& writer, const Store& store);

// ---- runtime: everything below works on Config::outfit for the current profile ----

Choice& current();
HatSetting current_hat_setting();
void set_hat_setting(HatSetting setting);
/** The stored color choice if it is unlocked now, else Classic. */
const ColorDef& current_color();
/** Stores a choice (does nothing for a locked or unknown color) and returns whether it was taken. */
bool set_color(const std::string& key);
bool is_unlocked(const ColorDef& color);
int unlocked_count();

/** Whether Tux wears the hat right now: the setting, the clock and the "Force Christmas Mode" switch. */
bool hat_worn_now();

/** The Tux sprite file for a color: "images/creatures/tux/tux.sprite", with the recolor fragment appended. */
std::string tux_sprite_file(const ColorDef& color);
const char* const TUX_SPRITE_FILE = "images/creatures/tux/tux.sprite";

/** Saves the config file (a no-op without one, and in unit tests that disabled saving). */
void set_saving_enabled(bool enabled);

} // namespace outfit
