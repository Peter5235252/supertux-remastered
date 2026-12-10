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
#include <set>
#include <string>
#include <vector>

class ReaderCollection;
class ReaderDocument;
class Writer;

/** The data behind the Museum: the jukebox's track catalog and which tracks a player has
 *  heard, and the "Then and Now" gallery pairs. The catalog, the unlock rule and the
 *  descriptor reader are pure so they can be unit-tested without a running game.
 *
 *  Heard tracks are stored per profile in the config file, in a `(museum ...)` section
 *  next to `(achievements ...)` (`Config::museum_heard`). */
namespace museum {

enum class Group { ANTARCTIC, FOREST, CASTLE, TROPICAL, MISC, RETRO };
constexpr int GROUP_COUNT = 6;

/** One jukebox track. `key` is the descriptor path without the "music/" prefix and
 *  the ".music" suffix, e.g. "antarctic/midday". The folder is the group. */
struct Track
{
  const char* key;
  Group group;
};

/** Every track a shipped level, worldmap or script plays, plus the invincibility theme
 *  Tux hears with a star. Tracks that nothing plays are left out on purpose (a locked
 *  entry nobody can ever unlock would be a tease); see museum_test.cpp. */
const std::vector<Track>& catalog();

/** The tracks of one group, in catalog order. */
std::vector<Track> tracks_in(Group group);

/** Translated group name ("Antarctic"). */
std::string group_name(Group group);

/** "music/antarctic/midday.music", as passed to SoundManager::play_music. */
std::string music_path(const Track& track);
/** "music/antarctic/midday.music" and "music/antarctic/midday.ogg" (with or without a
 *  leading slash) both give "antarctic/midday". Anything outside music/<group>/ gives "". */
std::string key_from_path(const std::string& music_path);
/** The group folder a key lives in ("antarctic" for "antarctic/midday"). */
bool group_from_key(const std::string& key, Group& group);

/** What a `.music` descriptor says. */
struct Descriptor
{
  std::string title;                //< empty when the file has no title
  std::vector<std::string> authors; //< empty when the file names nobody
};
Descriptor parse_descriptor(const ReaderDocument& doc);
/** Reads data/music/<key>.music; an unreadable file gives an empty descriptor. */
Descriptor load_descriptor(const std::string& key);

/** The shown title: the descriptor's, or the file name made readable
 *  ("forest_midday_alt" gives "Forest Midday Alt"). */
std::string display_title(const Descriptor& descriptor, const std::string& key);
/** "A", "A and B", "A, B and C"; empty when nobody is named. Translated. */
std::string composer_text(const std::vector<std::string>& authors);

/** Whether a track can be played. Heard tracks and, once the Retro Vault is open, the
 *  retro tracks are unlocked; developer mode unlocks everything. */
bool is_unlocked(const Track& track, const std::set<std::string>& heard, bool vault_open, bool developer_mode);
int unlocked_count(const std::vector<Track>& tracks, const std::set<std::string>& heard,
                   bool vault_open, bool developer_mode);

/** Per-profile heard tracks (keyed by Config::profile), as stored in the config file. */
using Store = std::map<int, std::set<std::string>>;
void read_store(const ReaderCollection& section, Store& store);
void write_store(Writer& writer, const Store& store);

// ---- runtime: works on Config::museum_heard for the current profile ----

/** Whether heard tracks are written to the config file at once (on by default; off for unit tests). */
void set_saving_enabled(bool enabled);

/** The tracks the current profile has heard. */
const std::set<std::string>& heard();
/** Called by SoundManager when a track starts: remembers it if it is a catalog track. */
void note_music_played(const std::string& music_path);
/** Whether the current profile has heard a track. */
bool has_heard(const std::string& key);

/** Jukebox previews. While a preview plays, SoundManager does not count it as heard
 *  (developer mode could otherwise unlock the whole list for good). */
void start_preview(const Track& track);
void stop_preview();
bool is_previewing();

// ---- the "Then and Now" gallery ----

struct Pair
{
  const char* classic; //< image file, relative to data/
  const char* current;
  bool pixel_art;      //< scale with whole-number steps and no smoothing
};
const std::vector<Pair>& pairs();

/** The name and the short caption of a pair, translated. */
struct PairText
{
  std::string name;
  std::string caption;
};
PairText pair_text(size_t index);

} // namespace museum
