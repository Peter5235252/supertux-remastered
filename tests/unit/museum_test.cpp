//  SuperTux - Unit tests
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

// The Museum: the jukebox track catalog (against the shipped music and levels), the unlock
// rule, the descriptor reader, the config round trip, hearing a track, and the gallery pairs.

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/museum.hpp"
#include "util/reader_collection.hpp"
#include "util/reader_document.hpp"
#include "util/reader_mapping.hpp"
#include "util/writer.hpp"

namespace fs = std::filesystem;
using namespace museum;

namespace {

fs::path data_dir() { return fs::path(SUPERTUX_GAME_DATA_DIR); }

std::string read_file(const fs::path& path)
{
  std::ifstream in(path);
  std::stringstream buf;
  buf << in.rdbuf();
  return buf.str();
}

/** Every music track (as "group/name") that a level, worldmap or script names. */
std::set<std::string> tracks_used_by_data()
{
  std::set<std::string> used;
  const std::regex music("music/([a-z]+/[A-Za-z0-9_.-]+)\\.(music|ogg)");
  for (const auto& entry : fs::recursive_directory_iterator(data_dir() / "levels"))
  {
    const std::string ext = entry.path().extension().string();
    if (!entry.is_regular_file() || (ext != ".stl" && ext != ".stwm" && ext != ".nut" && ext != ".txt"))
      continue;
    const std::string text = read_file(entry.path());
    for (auto it = std::sregex_iterator(text.begin(), text.end(), music); it != std::sregex_iterator(); ++it)
      used.insert((*it)[1].str());
  }
  return used;
}

std::set<std::string> catalog_keys()
{
  std::set<std::string> keys;
  for (const Track& track : catalog())
    keys.insert(track.key);
  return keys;
}

} // namespace

TEST(MuseumTest, the_catalog_has_unique_keys_and_every_group_is_used)
{
  EXPECT_EQ(catalog_keys().size(), catalog().size());
  for (int i = 0; i < GROUP_COUNT; ++i)
    EXPECT_FALSE(tracks_in(static_cast<Group>(i)).empty()) << "group " << i;
}

TEST(MuseumTest, every_catalog_track_has_a_descriptor_and_a_file_and_sits_in_its_folder)
{
  for (const Track& track : catalog())
  {
    const std::string key = track.key;
    Group group;
    ASSERT_TRUE(group_from_key(key, group)) << key;
    EXPECT_EQ(group, track.group) << key;

    const fs::path descriptor = data_dir() / "music" / (key + ".music");
    ASSERT_TRUE(fs::exists(descriptor)) << key;
    auto doc = ReaderDocument::from_string(read_file(descriptor), key);
    ASSERT_EQ(doc.get_root().get_name(), "supertux-music") << key;
    std::string ogg;
    doc.get_root().get_mapping().get("file", ogg);
    EXPECT_TRUE(fs::exists(descriptor.parent_path() / ogg)) << key << " -> " << ogg;
  }
}

TEST(MuseumTest, every_track_a_level_plays_is_in_the_catalog_and_every_catalog_track_is_played)
{
  const std::set<std::string> used = tracks_used_by_data();
  const std::set<std::string> keys = catalog_keys();

  // A new track in a level has to get a jukebox entry (or this test names it).
  for (const std::string& key : used)
  {
    if (!fs::exists(data_dir() / "music" / (key + ".music")))
      continue; // a bare .ogg with no descriptor, such as the level-done jingle
    EXPECT_TRUE(keys.count(key)) << key << " is played by a level but missing from museum::catalog()";
  }

  // A catalog track nothing plays could never unlock. The invincibility theme is played by
  // code (a star), not by a level.
  for (const std::string& key : keys)
  {
    if (key == "misc/invincible")
      continue;
    EXPECT_TRUE(used.count(key)) << key << " is in the catalog but no level plays it";
  }
}

TEST(MuseumTest, key_from_path_accepts_the_ways_a_track_is_named)
{
  EXPECT_EQ(key_from_path("music/antarctic/midday.music"), "antarctic/midday");
  EXPECT_EQ(key_from_path("/music/antarctic/midday.music"), "antarctic/midday");
  EXPECT_EQ(key_from_path("music/antarctic/midday.ogg"), "antarctic/midday");
  EXPECT_EQ(key_from_path("music/forest/forest-cave.music"), "forest/forest-cave");
  EXPECT_EQ(key_from_path(""), "");
  EXPECT_EQ(key_from_path("sounds/jump.wav"), "");
  EXPECT_EQ(key_from_path("music/unknowngroup/x.music"), "");
  EXPECT_EQ(key_from_path("music/antarctic/deep/x.music"), "");
  EXPECT_EQ(key_from_path("music/antarctic/readme.txt"), "");
}

TEST(MuseumTest, music_path_and_key_round_trip)
{
  for (const Track& track : catalog())
    EXPECT_EQ(key_from_path(music_path(track)), track.key);
}

TEST(MuseumTest, descriptor_reading_and_titles)
{
  auto doc = ReaderDocument::from_string(
    "(supertux-music (file \"x.ogg\") (title \"Boss Attack\") (authors \"A. Person\" \"B. Other\"))", "x");
  const Descriptor full = parse_descriptor(doc);
  EXPECT_EQ(full.title, "Boss Attack");
  ASSERT_EQ(full.authors.size(), 2u);
  EXPECT_EQ(full.authors[1], "B. Other");
  EXPECT_EQ(display_title(full, "antarctic/bossattack"), "Boss Attack");

  auto bare = ReaderDocument::from_string("(supertux-music (file \"x.ogg\"))", "x");
  const Descriptor none = parse_descriptor(bare);
  EXPECT_TRUE(none.title.empty());
  EXPECT_TRUE(none.authors.empty());
  EXPECT_EQ(display_title(none, "forest/forest_midday_alt"), "Forest Midday Alt");
  EXPECT_EQ(display_title(none, "forest/forest-cave"), "Forest Cave");
  EXPECT_EQ(display_title(none, "antarctic/midday"), "Midday");

  auto other = ReaderDocument::from_string("(something-else (title \"No\"))", "x");
  EXPECT_TRUE(parse_descriptor(other).title.empty());
}

TEST(MuseumTest, shipped_descriptors_give_a_title_and_the_classic_one_says_what_it_says)
{
  for (const Track& track : catalog())
  {
    auto doc = ReaderDocument::from_string(read_file(data_dir() / "music" / (std::string(track.key) + ".music")), track.key);
    EXPECT_FALSE(display_title(parse_descriptor(doc), track.key).empty()) << track.key;
  }
  auto classic = ReaderDocument::from_string(read_file(data_dir() / "music/retro/classic.music"), "classic");
  EXPECT_EQ(parse_descriptor(classic).title, "SuperTux 0.0.4 music");
}

TEST(MuseumTest, composer_text_joins_names)
{
  EXPECT_EQ(composer_text({}), "");
  EXPECT_EQ(composer_text({"A"}), "A");
  EXPECT_EQ(composer_text({"A", "B"}), "A and B");
  EXPECT_EQ(composer_text({"A", "B", "C"}), "A, B and C");
}

TEST(MuseumTest, unlock_rule)
{
  const Track forest{"forest/forest2", Group::FOREST};
  const Track retro{"retro/classic", Group::RETRO};
  const std::set<std::string> none;
  const std::set<std::string> heard_forest{"forest/forest2"};

  // A fresh profile hears nothing.
  EXPECT_FALSE(is_unlocked(forest, none, false, false));
  EXPECT_FALSE(is_unlocked(retro, none, false, false));
  // Hearing a track unlocks that track only.
  EXPECT_TRUE(is_unlocked(forest, heard_forest, false, false));
  EXPECT_FALSE(is_unlocked(Track{"forest/treeboss", Group::FOREST}, heard_forest, false, false));
  // The Retro Vault unlocks the retro tracks and nothing else.
  EXPECT_TRUE(is_unlocked(retro, none, true, false));
  EXPECT_FALSE(is_unlocked(forest, none, true, false));
  // A retro track heard on the way (the Redmond levels) stays unlocked with the vault closed.
  EXPECT_TRUE(is_unlocked(retro, {"retro/classic"}, false, false));
  // Developer mode unlocks everything.
  EXPECT_TRUE(is_unlocked(forest, none, false, true));
  EXPECT_TRUE(is_unlocked(retro, none, false, true));
}

TEST(MuseumTest, unlocked_count_counts_by_the_same_rule)
{
  const auto& all = catalog();
  EXPECT_EQ(unlocked_count(all, {}, false, false), 0);
  EXPECT_EQ(unlocked_count(all, {"misc/theme", "not/a/track"}, false, false), 1);
  EXPECT_EQ(unlocked_count(all, {}, false, true), static_cast<int>(all.size()));
  EXPECT_EQ(unlocked_count(tracks_in(Group::RETRO), {}, true, false),
            static_cast<int>(tracks_in(Group::RETRO).size()));
}

TEST(MuseumTest, the_store_round_trips_through_the_config_format)
{
  Store store;
  store[1] = {"antarctic/midday", "misc/theme"};
  store[3] = {"forest/forest2"};
  store[9]; // empty: not written

  std::ostringstream out;
  {
    Writer writer(out);
    writer.start_list("supertux-config");
    writer.start_list("museum");
    write_store(writer, store);
    writer.end_list("museum");
    writer.end_list("supertux-config");
  }
  auto doc = ReaderDocument::from_string(out.str(), "config");
  auto mapping = doc.get_root().get_mapping();
  std::optional<ReaderCollection> section;
  ASSERT_TRUE(mapping.get("museum", section));
  Store back;
  read_store(*section, back);
  ASSERT_EQ(back.size(), 2u);
  EXPECT_EQ(back[1], store[1]);
  EXPECT_EQ(back[3], store[3]);
}

TEST(MuseumTest, a_config_without_the_section_or_with_an_empty_profile_reads_fine)
{
  auto doc = ReaderDocument::from_string("(supertux-config (museum (profile (id 2) (heard))))", "config");
  auto mapping = doc.get_root().get_mapping();
  std::optional<ReaderCollection> section;
  ASSERT_TRUE(mapping.get("museum", section));
  Store back;
  read_store(*section, back);
  ASSERT_EQ(back.count(2), 1u);
  EXPECT_TRUE(back[2].empty());
}

class MuseumRuntimeTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    m_previous = g_config;
    g_config = &m_config;
    g_config->profile = 6;
    set_saving_enabled(false); // do not write a config file from the tests
  }

  void TearDown() override
  {
    stop_preview();
    set_saving_enabled(true);
    g_config = m_previous;
  }

private:
  Config m_config;
  Config* m_previous = nullptr;
};

TEST_F(MuseumRuntimeTest, playing_a_catalog_track_unlocks_it_for_this_profile_only)
{
  EXPECT_FALSE(has_heard("antarctic/midday"));
  note_music_played("music/antarctic/midday.music");
  EXPECT_TRUE(has_heard("antarctic/midday"));
  EXPECT_EQ(heard().size(), 1u);
  note_music_played("/music/antarctic/midday.music"); // again: still one
  EXPECT_EQ(heard().size(), 1u);

  g_config->profile = 7;
  EXPECT_FALSE(has_heard("antarctic/midday"));
  g_config->profile = 6;
  EXPECT_TRUE(has_heard("antarctic/midday"));
}

TEST_F(MuseumRuntimeTest, things_that_are_not_catalog_tracks_are_ignored)
{
  note_music_played("");
  note_music_played("music/misc/leveldone.ogg");
  note_music_played("music/antarctic/not_a_real_track.music");
  note_music_played("sounds/jump.wav");
  EXPECT_TRUE(heard().empty());
}

TEST_F(MuseumRuntimeTest, a_jukebox_preview_does_not_count_as_hearing_it)
{
  const Track track = catalog().front();
  start_preview(track);
  EXPECT_TRUE(is_previewing());
  note_music_played(music_path(track));
  EXPECT_TRUE(heard().empty());

  stop_preview();
  EXPECT_FALSE(is_previewing());
  note_music_played(music_path(track));
  EXPECT_TRUE(has_heard(track.key));
}

TEST(MuseumGalleryTest, every_pair_has_two_existing_images_and_a_caption)
{
  ASSERT_FALSE(pairs().empty());
  for (size_t i = 0; i < pairs().size(); ++i)
  {
    const Pair& pair = pairs()[i];
    EXPECT_TRUE(fs::exists(data_dir() / pair.classic)) << pair.classic;
    EXPECT_TRUE(fs::exists(data_dir() / pair.current)) << pair.current;
    const PairText text = pair_text(i);
    EXPECT_FALSE(text.name.empty()) << i;
    EXPECT_FALSE(text.caption.empty()) << i;
  }
  EXPECT_TRUE(pair_text(pairs().size()).name.empty());
}

TEST(MuseumGalleryTest, the_classic_side_comes_from_the_retro_art)
{
  // The captions call these "classic": the files are the retro ones, nothing newer.
  for (const Pair& pair : pairs())
  {
    const std::string classic = pair.classic;
    const bool retro_name = classic.find("retro") != std::string::npos ||
                            classic.find("box-full") != std::string::npos; // retroblock.sprite's image
    EXPECT_TRUE(retro_name) << classic;
  }
}
