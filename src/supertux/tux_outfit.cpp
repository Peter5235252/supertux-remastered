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

#include "supertux/tux_outfit.hpp"

#include <ctime>

#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "util/gettext.hpp"
#include "util/reader_collection.hpp"
#include "util/reader_mapping.hpp"
#include "util/reader_object.hpp"
#include "util/writer.hpp"

namespace outfit {

namespace {

const char* const HAT_KEYS[HAT_SETTING_COUNT] = {"auto", "always", "never"};

bool s_saving = true;
Choice s_scratch; // used when there is no config (unit tests)

} // namespace

const char*
hat_key(HatSetting setting)
{
  const int i = static_cast<int>(setting);
  return i >= 0 && i < HAT_SETTING_COUNT ? HAT_KEYS[i] : HAT_KEYS[0];
}

std::optional<HatSetting>
hat_from_key(const std::string& key)
{
  for (int i = 0; i < HAT_SETTING_COUNT; ++i)
    if (key == HAT_KEYS[i])
      return static_cast<HatSetting>(i);
  return std::nullopt;
}

HatSetting
hat_from_key_or_default(const std::string& key)
{
  return hat_from_key(key).value_or(HatSetting::AUTO);
}

bool
is_santa_season(int month, int mday)
{
  return month == 11 && mday >= 6;
}

bool
hat_worn(HatSetting setting, bool season)
{
  switch (setting)
  {
    case HatSetting::ALWAYS: return true;
    case HatSetting::NEVER: return false;
    case HatSetting::AUTO: break;
  }
  return season;
}

// ---------------------------------------------------------------------------
// Colors

const std::vector<ColorDef>&
colors()
{
  // Body hue (degrees), saturation and brightness gain (thousandths), beak and feet hue shift.
  // The art is dark, so every color lifts the brightness; see video/recolor.hpp.
  static const std::vector<ColorDef> palette = {
    {"classic",   Recolor{0, 0, 1000, 0},      std::nullopt},
    {"glacier",   Recolor{205, 600, 1800, 0},  std::nullopt},
    {"berry",     Recolor{328, 520, 1800, 0},  achievements::BACKFLIP},
    {"meadow",    Recolor{128, 560, 1800, 0},  achievements::BEAT_GHOST_TREE},
    {"ember",     Recolor{6, 700, 1800, 0},    achievements::PERFECT_LEVEL},
    {"twilight",  Recolor{266, 520, 1800, 0},  achievements::FINISH_STORY},
    // The look of SuperTux 0.1: pitch-black feathers and a lemon-yellow beak and feet.
    {"classic_01", Recolor{0, 0, 600, 14},     achievements::VAULT_FINISHED},
  };
  return palette;
}

const ColorDef*
find_color(const std::string& key)
{
  for (const ColorDef& color : colors())
    if (key == color.key)
      return &color;
  return nullptr;
}

std::string
color_name(const ColorDef& color)
{
  const std::string key = color.key;
  if (key == "glacier") return _("Glacier");
  if (key == "berry") return _("Berry");
  if (key == "meadow") return _("Meadow");
  if (key == "ember") return _("Ember");
  if (key == "twilight") return _("Twilight");
  if (key == "classic_01") return _("Classic 0.1");
  return _("Classic");
}

std::string
color_quip(const ColorDef& color)
{
  const std::string key = color.key;
  if (key == "glacier") return _("Cool, calm and a little frosty.");
  if (key == "berry") return _("Fresh from the berry patch. Stains not included.");
  if (key == "meadow") return _("Blends right in with the forest. Mostly.");
  if (key == "ember") return _("Hot stuff. Does not actually set anything on fire.");
  if (key == "twilight") return _("For penguins who stay up past sunset.");
  if (key == "classic_01") return _("The old-school look: pitch-black feathers and a lemon-yellow beak.");
  return _("The original. Tux has been rocking this look for years.");
}

std::string
color_unlock_hint(const ColorDef& color)
{
  return color.unlock ? achievements::definition(*color.unlock).hint : std::string();
}

bool
is_color_unlocked(const ColorDef& color, const std::set<std::string>& unlocked_achievements, bool developer_mode)
{
  if (!color.unlock || developer_mode)
    return true;
  return unlocked_achievements.count(achievements::key(*color.unlock)) != 0;
}

const ColorDef&
usable_color(const std::string& chosen, const std::set<std::string>& unlocked_achievements, bool developer_mode)
{
  const ColorDef* color = find_color(chosen);
  if (color && is_color_unlocked(*color, unlocked_achievements, developer_mode))
    return *color;
  return colors().front();
}

int
unlocked_color_count(const std::set<std::string>& unlocked_achievements, bool developer_mode)
{
  int n = 0;
  for (const ColorDef& color : colors())
    if (is_color_unlocked(color, unlocked_achievements, developer_mode))
      ++n;
  return n;
}

// ---------------------------------------------------------------------------
// Storage

void
read_store(const ReaderCollection& section, Store& store)
{
  for (const auto& node : section.get_objects())
  {
    if (node.get_name() != "profile")
      continue;
    auto mapping = node.get_mapping();
    int id = 0;
    if (!mapping.get("id", id))
      continue;

    Choice choice;
    std::string hat;
    if (mapping.get("hat", hat))
      choice.hat = hat_key(hat_from_key_or_default(hat)); // text from a newer or damaged file: back to Auto
    std::string color;
    if (mapping.get("color", color) && !color.empty())
      choice.color = color; // an unknown key is kept for a newer version and treated as Classic until then
    store[id] = std::move(choice);
  }
}

void
write_store(Writer& writer, const Store& store)
{
  for (const auto& [profile, choice] : store)
  {
    if (choice.is_default())
      continue;
    writer.start_list("profile");
    writer.write("id", profile);
    writer.write("hat", choice.hat);
    writer.write("color", choice.color);
    writer.end_list("profile");
  }
}

// ---------------------------------------------------------------------------
// Runtime

Choice&
current()
{
  return g_config ? g_config->outfit[g_config->profile] : s_scratch;
}

HatSetting
current_hat_setting()
{
  return hat_from_key_or_default(current().hat);
}

void
set_hat_setting(HatSetting setting)
{
  current().hat = hat_key(setting);
  if (g_config && s_saving)
    g_config->save();
}

namespace {

bool developer() { return g_config && g_config->developer_mode; }

const std::set<std::string>& unlocked_achievement_keys() { return achievements::current().unlocked; }

} // namespace

const ColorDef&
current_color()
{
  return usable_color(current().color, unlocked_achievement_keys(), developer());
}

bool
set_color(const std::string& key)
{
  const ColorDef* color = find_color(key);
  if (!color || !is_color_unlocked(*color, unlocked_achievement_keys(), developer()))
    return false;
  current().color = color->key;
  if (g_config && s_saving)
    g_config->save();
  return true;
}

bool
is_unlocked(const ColorDef& color)
{
  return is_color_unlocked(color, unlocked_achievement_keys(), developer());
}

int
unlocked_count()
{
  return unlocked_color_count(unlocked_achievement_keys(), developer());
}

bool
hat_worn_now()
{
  const HatSetting setting = current_hat_setting();
  if (setting != HatSetting::AUTO)
    return hat_worn(setting, false);
  if (!g_config)
    return false;

  // Config::is_christmas() is the title screen's check: the season window or the forced switch.
  // The date part reads the clock and the time zone, so look at it once a minute, not every frame.
  if (g_config->christmas_mode)
    return true;
  static std::time_t checked = 0;
  static bool season = false;
  const std::time_t now = std::time(nullptr);
  if (checked == 0 || now < checked || now - checked >= 60)
  {
    checked = now;
    season = g_config->is_christmas();
  }
  return season;
}

std::string
tux_sprite_file(const ColorDef& color)
{
  return recolor::append_fragment(TUX_SPRITE_FILE, color.recolor);
}

void
set_saving_enabled(bool enabled)
{
  s_saving = enabled;
}

} // namespace outfit
