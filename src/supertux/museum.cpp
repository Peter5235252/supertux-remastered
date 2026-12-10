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

#include "supertux/museum.hpp"

#include <algorithm>
#include <fmt/format.h>

#include "editor/editor.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "util/gettext.hpp"
#include "util/log.hpp"
#include "util/reader_collection.hpp"
#include "util/reader_document.hpp"
#include "util/reader_mapping.hpp"
#include "util/reader_object.hpp"
#include "util/writer.hpp"

namespace museum {

const std::vector<Track>&
catalog()
{
  static const std::vector<Track> tracks = {
    {"antarctic/airship_remix-2", Group::ANTARCTIC},
    {"antarctic/cavetheme", Group::ANTARCTIC},
    {"antarctic/cavetheme_alt", Group::ANTARCTIC},
    {"antarctic/chipdisko", Group::ANTARCTIC},
    {"antarctic/crystalmine_intro", Group::ANTARCTIC},
    {"antarctic/crystalmine_main", Group::ANTARCTIC},
    {"antarctic/glacier", Group::ANTARCTIC},
    {"antarctic/midday", Group::ANTARCTIC},
    {"antarctic/midday_alt", Group::ANTARCTIC},
    {"antarctic/night", Group::ANTARCTIC},
    {"antarctic/skylevel", Group::ANTARCTIC},
    {"antarctic/snowfort", Group::ANTARCTIC},
    {"antarctic/sunset", Group::ANTARCTIC},
    {"antarctic/underwater", Group::ANTARCTIC},
    {"antarctic/voc_night_alt", Group::ANTARCTIC},
    {"antarctic/worldmap_ice", Group::ANTARCTIC},
    {"antarctic/yetiboss", Group::ANTARCTIC},
    {"forest/bright_thunders", Group::FOREST},
    {"forest/call_of_the_winding_path", Group::FOREST},
    {"forest/counter_current", Group::FOREST},
    {"forest/deeply_rooted", Group::FOREST},
    {"forest/forest-cave", Group::FOREST},
    {"forest/forest-sprint", Group::FOREST},
    {"forest/forest2", Group::FOREST},
    {"forest/forest3", Group::FOREST},
    {"forest/forest_midday", Group::FOREST},
    {"forest/forest_midday_alt", Group::FOREST},
    {"forest/ghostforest", Group::FOREST},
    {"forest/ghostforest2", Group::FOREST},
    {"forest/ghostforest_map", Group::FOREST},
    {"forest/greatgigantic", Group::FOREST},
    {"forest/march_of_the_malevolent", Group::FOREST},
    {"forest/new_forest_map", Group::FOREST},
    {"forest/shallow-green", Group::FOREST},
    {"forest/treeboss", Group::FOREST},
    {"forest/wisphunt", Group::FOREST},
    {"castle/darkforestkeep", Group::CASTLE},
    {"castle/icecastle", Group::CASTLE},
    {"tropical/saharan_penguin", Group::TROPICAL},
    {"tropical/tropicalbreeze", Group::TROPICAL},
    {"misc/calm_ocean", Group::MISC},
    {"misc/christmas_theme", Group::MISC},
    {"misc/credits", Group::MISC},
    {"misc/intro", Group::MISC},
    {"misc/invincible", Group::MISC},
    {"misc/theme", Group::MISC},
    {"retro/cave_old", Group::RETRO},
    {"retro/classic", Group::RETRO},
    {"retro/fortress_old", Group::RETRO},
    {"retro/ice_music", Group::RETRO},
    {"retro/theme_old", Group::RETRO},
    {"retro/worldmap_old", Group::RETRO},
  };
  return tracks;
}

std::vector<Track>
tracks_in(Group group)
{
  std::vector<Track> result;
  for (const Track& track : catalog())
    if (track.group == group)
      result.push_back(track);
  return result;
}

std::string
group_name(Group group)
{
  switch (group)
  {
    case Group::ANTARCTIC: return _("Antarctic");
    case Group::FOREST: return _("Forest");
    case Group::CASTLE: return _("Castle");
    case Group::TROPICAL: return _("Tropical");
    case Group::MISC: return _("Misc");
    case Group::RETRO: return _("Retro");
  }
  return "";
}

std::string
music_path(const Track& track)
{
  return std::string("music/") + track.key + ".music";
}

namespace {

const char* const GROUP_DIRS[GROUP_COUNT] = {"antarctic", "forest", "castle", "tropical", "misc", "retro"};

bool has_suffix(const std::string& s, const std::string& suffix)
{
  return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

} // namespace

std::string
key_from_path(const std::string& path)
{
  std::string p = path;
  while (!p.empty() && p.front() == '/')
    p.erase(0, 1);
  if (p.compare(0, 6, "music/") != 0)
    return "";
  p.erase(0, 6);
  if (has_suffix(p, ".music"))
    p.erase(p.size() - 6);
  else if (has_suffix(p, ".ogg"))
    p.erase(p.size() - 4);
  else
    return "";
  Group group;
  if (!group_from_key(p, group) || p.find('/', p.find('/') + 1) != std::string::npos)
    return "";
  return p;
}

bool
group_from_key(const std::string& key, Group& group)
{
  const size_t slash = key.find('/');
  if (slash == std::string::npos || slash + 1 >= key.size())
    return false;
  const std::string dir = key.substr(0, slash);
  for (int i = 0; i < GROUP_COUNT; ++i)
  {
    if (dir == GROUP_DIRS[i])
    {
      group = static_cast<Group>(i);
      return true;
    }
  }
  return false;
}

Descriptor
parse_descriptor(const ReaderDocument& doc)
{
  Descriptor result;
  auto root = doc.get_root();
  if (root.get_name() != "supertux-music")
    return result;
  auto mapping = root.get_mapping();
  mapping.get("title", result.title);
  mapping.get("authors", result.authors);
  return result;
}

Descriptor
load_descriptor(const std::string& key)
{
  try
  {
    return parse_descriptor(ReaderDocument::from_file("music/" + key + ".music"));
  }
  catch (const std::exception& err)
  {
    log_warning << "Museum: cannot read the music descriptor for " << key << ": " << err.what() << std::endl;
    return {};
  }
}

std::string
display_title(const Descriptor& descriptor, const std::string& key)
{
  if (!descriptor.title.empty())
    return descriptor.title;

  std::string name = key.substr(key.find('/') == std::string::npos ? 0 : key.find('/') + 1);
  bool start = true;
  for (char& c : name)
  {
    if (c == '_' || c == '-')
    {
      c = ' ';
      start = true;
    }
    else
    {
      if (start && c >= 'a' && c <= 'z')
        c = static_cast<char>(c - 'a' + 'A');
      start = false;
    }
  }
  return name;
}

std::string
composer_text(const std::vector<std::string>& authors)
{
  if (authors.empty())
    return "";
  std::string text = authors.front();
  for (size_t i = 1; i < authors.size(); ++i)
  {
    if (i + 1 == authors.size())
      text = fmt::format(fmt::runtime(_("{} and {}")), text, authors[i]);
    else
      text = fmt::format(fmt::runtime(_("{}, {}")), text, authors[i]);
  }
  return text;
}

bool
is_unlocked(const Track& track, const std::set<std::string>& heard_keys, bool vault_open, bool developer_mode)
{
  if (developer_mode)
    return true;
  if (track.group == Group::RETRO && vault_open)
    return true;
  return heard_keys.count(track.key) > 0;
}

int
unlocked_count(const std::vector<Track>& tracks, const std::set<std::string>& heard_keys,
               bool vault_open, bool developer_mode)
{
  int count = 0;
  for (const Track& track : tracks)
    if (is_unlocked(track, heard_keys, vault_open, developer_mode))
      ++count;
  return count;
}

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
    std::vector<std::string> keys;
    mapping.get("heard", keys);
    store[id] = std::set<std::string>(keys.begin(), keys.end());
  }
}

void
write_store(Writer& writer, const Store& store)
{
  for (const auto& [profile, keys] : store)
  {
    if (keys.empty())
      continue;
    writer.start_list("profile");
    writer.write("id", profile);
    writer.write("heard", std::vector<std::string>(keys.begin(), keys.end()));
    writer.end_list("profile");
  }
}

// ---------------------------------------------------------------------------
// Runtime

namespace {

bool s_saving = true;
std::string s_preview_key;
std::set<std::string> s_scratch; // used when there is no config (unit tests)

std::set<std::string>& current()
{
  return g_config ? g_config->museum_heard[g_config->profile] : s_scratch;
}

} // namespace

void
set_saving_enabled(bool enabled)
{
  s_saving = enabled;
}

const std::set<std::string>&
heard()
{
  return current();
}

bool
has_heard(const std::string& key)
{
  return current().count(key) > 0;
}

void
note_music_played(const std::string& path)
{
  if (g_config == nullptr || Editor::is_active())
    return;
  const std::string key = key_from_path(path);
  if (key.empty() || key == s_preview_key)
    return;
  const auto& tracks = catalog();
  if (std::none_of(tracks.begin(), tracks.end(), [&key](const Track& t) { return key == t.key; }))
    return;
  if (current().insert(key).second && s_saving)
    g_config->save();
}

void
start_preview(const Track& track)
{
  s_preview_key = track.key;
}

void
stop_preview()
{
  s_preview_key.clear();
}

bool
is_previewing()
{
  return !s_preview_key.empty();
}

const std::vector<Pair>&
pairs()
{
  static const std::vector<Pair> list = {
    {"images/decal/retro/tux_old.png", "images/creatures/tux/big/stand-0.png", true},
    {"images/decal/retro/penny_old.png", "images/creatures/penny/stand-0.png", true},
    {"images/objects/coin/retro_coin-0.png", "images/objects/coin/coin-0.png", true},
    {"images/objects/bonus_block/box-full.png", "images/objects/bonus_block/full-0.png", true},
    {"images/tiles/retro/nolok-statue-retro.png", "images/tiles/castle/nolok-statue.png", true},
    {"images/decal/retro/title_old-0.png", "images/engine/menu/logo.png", false},
  };
  return list;
}

PairText
pair_text(size_t index)
{
  switch (index)
  {
    case 0: return {_("Tux"), _("Tux, then and now. Same flippers, same attitude, a few more pixels.")};
    case 1: return {_("Penny"), _("Penny, classic and current. Same penguin, different outfit.")};
    case 2: return {_("Coins"), _("Coins: still shiny and still worth chasing.")};
    case 3: return {_("Bonus Blocks"), _("Bonus blocks. Different paint, same surprises inside.")};
    case 4: return {_("Nolok's Statue"), _("Nolok's statue, classic pose next to the current bust. Neither one blinks.")};
    case 5: return {_("Title Screen"), _("The 2020 Revenge in Redmond anniversary title card next to the current logo.")};
    default: return {};
  }
}

} // namespace museum
