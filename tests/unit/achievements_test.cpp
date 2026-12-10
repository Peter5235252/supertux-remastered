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

// Achievement conditions (pure), how progress is derived from level records, the config
// round trip, and the runtime counters and toast queue.

#include <gtest/gtest.h>

#include <set>
#include <sstream>

#include "supertux/achievements.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "util/reader_collection.hpp"
#include "util/reader_document.hpp"
#include "util/reader_mapping.hpp"
#include "util/writer.hpp"

using namespace achievements;

namespace {

records::LevelRecord lvl(const std::string& file, bool solved, bool perfect = false,
                         int secrets = 0, int total_secrets = 0, int total_coins = 0)
{
  records::LevelRecord l;
  l.file = file;
  l.solved = solved;
  l.perfect = perfect;
  l.has_stats = solved;
  l.secrets = secrets;
  l.total_secrets = total_secrets;
  l.total_coins = total_coins;
  return l;
}

records::LevelRecord cutscene(const std::string& file, bool solved)
{
  records::LevelRecord l = lvl(file, solved);
  l.cutscene = true;
  return l;
}

records::WorldRecord world(const std::string& id, std::vector<records::LevelRecord> levels)
{
  records::WorldRecord w;
  w.id = id;
  w.levels = std::move(levels);
  return w;
}

bool unlocked_in(const ProfileData& data, Id id) { return data.unlocked.count(key(id)) != 0; }

} // namespace

// ---- table sanity -------------------------------------------------------------------

TEST(AchievementsTest, keys_are_unique_and_round_trip)
{
  std::set<std::string> seen;
  for (int i = 0; i < COUNT; ++i)
  {
    const std::string k = key(static_cast<Id>(i));
    EXPECT_FALSE(k.empty());
    EXPECT_TRUE(seen.insert(k).second) << k;
    ASSERT_TRUE(id_from_key(k).has_value());
    EXPECT_EQ(*id_from_key(k), static_cast<Id>(i));
  }
  EXPECT_FALSE(id_from_key("nope").has_value());
  EXPECT_GE(static_cast<int>(COUNT), 10);
  EXPECT_LE(static_cast<int>(COUNT), 14);
}

TEST(AchievementsTest, every_achievement_has_friendly_ascii_texts)
{
  std::set<std::string> titles;
  for (int i = 0; i < COUNT; ++i)
  {
    const Definition d = definition(static_cast<Id>(i));
    EXPECT_FALSE(d.title.empty());
    EXPECT_FALSE(d.description.empty());
    EXPECT_FALSE(d.hint.empty());
    EXPECT_TRUE(titles.insert(d.title).second) << d.title;
    EXPECT_LE(d.title.size(), 24u) << d.title;
    EXPECT_NE(d.title, "???");
    // Plain ASCII: no emoji or fancy punctuation.
    for (const std::string* text : {&d.title, &d.description, &d.hint})
      for (unsigned char c : *text)
        EXPECT_LT(c, 128) << *text;
    // The hint must not simply repeat the description (locked entries stay vague).
    EXPECT_NE(d.hint, d.description);
  }
}

// ---- conditions ---------------------------------------------------------------------

TEST(AchievementsTest, nothing_is_met_without_progress)
{
  const Progress none;
  for (int i = 0; i < COUNT; ++i)
    EXPECT_FALSE(is_met(static_cast<Id>(i), none)) << key(static_cast<Id>(i));
}

TEST(AchievementsTest, each_flag_unlocks_only_its_own_achievement)
{
  struct Case { Id id; bool Progress::*flag; };
  const Case cases[] = {
    {BEAT_YETI, &Progress::beat_yeti},
    {BEAT_GHOST_TREE, &Progress::beat_ghost_tree},
    {FINISH_STORY, &Progress::finished_story},
    {ICY_SECRETS, &Progress::all_icy_secrets},
    {PERFECT_LEVEL, &Progress::perfect_level},
    {PERFECT_WORLD, &Progress::perfected_world},
    {FISHCRUMBS, &Progress::found_fishcrumbs},
    {VAULT_VISITOR, &Progress::entered_vault},
    {VAULT_FINISHED, &Progress::finished_vault},
    {MENAGERIE_FINISHED, &Progress::finished_menagerie},
  };
  for (const Case& c : cases)
  {
    Progress p;
    p.*(c.flag) = true;
    for (int i = 0; i < COUNT; ++i)
      EXPECT_EQ(is_met(static_cast<Id>(i), p), static_cast<Id>(i) == c.id) << key(c.id) << " vs " << i;
  }
}

TEST(AchievementsTest, counter_thresholds)
{
  Progress p;
  p.counters.coins = COIN_GOAL - 1;
  EXPECT_FALSE(is_met(COIN_HOARDER, p));
  p.counters.coins = COIN_GOAL;
  EXPECT_TRUE(is_met(COIN_HOARDER, p));

  p.counters.buttjumps = BUTTJUMP_GOAL - 1;
  EXPECT_FALSE(is_met(BUTTJUMPS, p));
  p.counters.buttjumps = BUTTJUMP_GOAL;
  EXPECT_TRUE(is_met(BUTTJUMPS, p));

  EXPECT_FALSE(is_met(BACKFLIP, p));
  p.counters.backflips = 1;
  EXPECT_TRUE(is_met(BACKFLIP, p));

  EXPECT_FALSE(is_met(HITLESS, p));
  p.counters.hitless_levels = 1;
  EXPECT_TRUE(is_met(HITLESS, p));
}

// ---- progress from level records ------------------------------------------------------

TEST(AchievementsTest, bosses_and_story_come_from_solved_nodes)
{
  const auto worlds = std::vector<records::WorldRecord>{
    world("world1", {lvl("yeti_boss.stl", true)}),
    world("world2", {lvl("ghosttree_boss.stl", false)}),
    world("world3", {cutscene("midway_note.stl", true), cutscene("nolok_finale.stl", false)}),
  };
  const Progress p = progress_from_records(worlds, {});
  EXPECT_TRUE(p.beat_yeti);
  EXPECT_FALSE(p.beat_ghost_tree);
  EXPECT_TRUE(p.found_fishcrumbs);
  EXPECT_FALSE(p.finished_story);
}

TEST(AchievementsTest, the_same_file_name_in_another_world_does_not_count)
{
  const auto worlds = std::vector<records::WorldRecord>{world("bonus1", {lvl("yeti_boss.stl", true)})};
  EXPECT_FALSE(progress_from_records(worlds, {}).beat_yeti);
}

TEST(AchievementsTest, icy_secrets_need_every_level_solved_with_every_secret)
{
  auto icy = [](bool b_found, bool b_solved) {
    return std::vector<records::WorldRecord>{world("world1", {
      lvl("a.stl", true, false, 2, 2),
      lvl("b.stl", b_solved, false, b_found ? 1 : 0, 1),
      lvl("plain.stl", true, false, 0, 0),
      cutscene("intro.stl", false),               // cutscenes are ignored
    })};
  };
  EXPECT_TRUE(progress_from_records(icy(true, true), {}).all_icy_secrets);
  EXPECT_FALSE(progress_from_records(icy(false, true), {}).all_icy_secrets); // one secret missed
  EXPECT_FALSE(progress_from_records(icy(true, false), {}).all_icy_secrets); // a level not finished

  // No level with a secret at all does not count as "found them all".
  const auto no_secrets = std::vector<records::WorldRecord>{world("world1", {lvl("a.stl", true)})};
  EXPECT_FALSE(progress_from_records(no_secrets, {}).all_icy_secrets);
  EXPECT_FALSE(progress_from_records({}, {}).all_icy_secrets);
}

TEST(AchievementsTest, perfect_level_and_perfect_world)
{
  // A level with nothing to collect is "perfect" the moment it is solved: not meaningful.
  auto trivially = std::vector<records::WorldRecord>{world("world2", {lvl("a.stl", true, true)})};
  EXPECT_FALSE(progress_from_records(trivially, {}).perfect_level);

  auto real = std::vector<records::WorldRecord>{world("world2", {
    lvl("a.stl", true, true, 0, 0, 5), lvl("b.stl", true, false, 0, 0, 5)})};
  Progress p = progress_from_records(real, {});
  EXPECT_TRUE(p.perfect_level);
  EXPECT_FALSE(p.perfected_world);

  real[0].levels[1].perfect = true;
  EXPECT_TRUE(progress_from_records(real, {}).perfected_world);
}

TEST(AchievementsTest, retro_vault_visit_and_finish)
{
  auto vault = [](bool intro, bool l1, bool l2) {
    return std::vector<records::WorldRecord>{world("retro_vault", {
      cutscene("intro.stl", intro), lvl("a.stl", l1), lvl("b.stl", l2)})};
  };
  Progress none = progress_from_records(vault(false, false, false), {});
  EXPECT_FALSE(none.entered_vault);
  EXPECT_FALSE(none.finished_vault);

  Progress entered = progress_from_records(vault(true, false, false), {});
  EXPECT_TRUE(entered.entered_vault);
  EXPECT_FALSE(entered.finished_vault);

  Progress half = progress_from_records(vault(true, true, false), {});
  EXPECT_FALSE(half.finished_vault);

  Progress done = progress_from_records(vault(true, true, true), {});
  EXPECT_TRUE(done.finished_vault);
}

TEST(AchievementsTest, menagerie_is_finished_when_every_level_is_solved)
{
  auto zoo = [](bool intro, bool l1, bool l2) {
    return std::vector<records::WorldRecord>{world("menagerie", {
      cutscene("intro.stl", intro), lvl("a.stl", l1), lvl("b.stl", l2)})};
  };
  EXPECT_FALSE(progress_from_records(zoo(false, false, false), {}).finished_menagerie);
  EXPECT_FALSE(progress_from_records(zoo(true, true, false), {}).finished_menagerie);
  EXPECT_TRUE(progress_from_records(zoo(true, true, true), {}).finished_menagerie);
}

TEST(AchievementsTest, coin_progress_is_the_larger_of_counter_and_savegame_sum)
{
  records::LevelRecord l = lvl("a.stl", true);
  l.coins = 400;
  const auto worlds = std::vector<records::WorldRecord>{world("world1", {l})};
  Counters c;
  c.coins = 100;
  EXPECT_EQ(progress_from_records(worlds, c).counters.coins, 400);
  c.coins = 900;
  EXPECT_EQ(progress_from_records(worlds, c).counters.coins, 900);
}

// ---- unlocking ----------------------------------------------------------------------

TEST(AchievementsTest, unlock_new_reports_each_achievement_once)
{
  ProfileData data;
  Progress p;
  p.beat_yeti = true;
  p.counters.backflips = 2;

  std::vector<Id> first = unlock_new(data, p);
  ASSERT_EQ(first.size(), 2u);
  EXPECT_EQ(first[0], BEAT_YETI);
  EXPECT_EQ(first[1], BACKFLIP);

  EXPECT_TRUE(unlock_new(data, p).empty());

  // An unlock is never taken back, even if the progress it came from is gone.
  EXPECT_TRUE(unlock_new(data, Progress{}).empty());
  EXPECT_TRUE(unlocked_in(data, BEAT_YETI));
  EXPECT_TRUE(unlocked_in(data, BACKFLIP));
}

// ---- config round trip --------------------------------------------------------------

TEST(AchievementsTest, store_round_trips_through_the_config_format)
{
  Store store;
  store[1].unlocked = {"beat_yeti", "backflip", "from_a_newer_version"};
  store[1].counters = {120, 7, 1, 2};
  store[3].counters.coins = 5;
  store[9]; // empty: not written

  std::ostringstream out;
  {
    Writer writer(out);
    writer.start_list("supertux-config");
    writer.start_list("achievements");
    write_store(writer, store);
    writer.end_list("achievements");
    writer.end_list("supertux-config");
  }

  auto doc = ReaderDocument::from_string(out.str(), "config");
  auto mapping = doc.get_root().get_mapping();
  std::optional<ReaderCollection> section;
  ASSERT_TRUE(mapping.get("achievements", section));

  Store back;
  read_store(*section, back);
  ASSERT_EQ(back.size(), 2u);
  EXPECT_EQ(back[1].unlocked, store[1].unlocked);
  EXPECT_EQ(back[1].counters.coins, 120);
  EXPECT_EQ(back[1].counters.buttjumps, 7);
  EXPECT_EQ(back[1].counters.backflips, 1);
  EXPECT_EQ(back[1].counters.hitless_levels, 2);
  EXPECT_EQ(back[3].counters.coins, 5);
  EXPECT_TRUE(back[3].unlocked.empty());
}

TEST(AchievementsTest, an_empty_store_writes_an_empty_section_that_reads_back_empty)
{
  std::ostringstream out;
  {
    Writer writer(out);
    writer.start_list("supertux-config");
    writer.start_list("achievements");
    write_store(writer, Store{});
    writer.end_list("achievements");
    writer.end_list("supertux-config");
  }
  auto doc = ReaderDocument::from_string(out.str(), "config");
  auto mapping = doc.get_root().get_mapping();
  std::optional<ReaderCollection> section;
  ASSERT_TRUE(mapping.get("achievements", section));
  Store back;
  read_store(*section, back);
  EXPECT_TRUE(back.empty());
}

TEST(AchievementsTest, a_profile_with_an_empty_unlock_list_reads_fine)
{
  auto doc = ReaderDocument::from_string(
    "(supertux-config (achievements (profile (id 2) (unlocked) (coins 4) (buttjumps 0))))", "config");
  auto mapping = doc.get_root().get_mapping();
  std::optional<ReaderCollection> section;
  ASSERT_TRUE(mapping.get("achievements", section));
  Store back;
  read_store(*section, back);
  ASSERT_EQ(back.count(2), 1u);
  EXPECT_TRUE(back[2].unlocked.empty());
  EXPECT_EQ(back[2].counters.coins, 4);
  EXPECT_EQ(back[2].counters.backflips, 0); // absent keys stay zero
}

// ---- runtime: counters, hits and the toast queue -----------------------------------------

class AchievementsRuntimeTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    m_previous = g_config;
    g_config = &m_config;
    g_config->profile = 4;
    set_saving_enabled(false); // do not write a config file from the tests
    clear_toasts();
    note_level_started();
  }

  void TearDown() override
  {
    clear_toasts();
    set_saving_enabled(true);
    g_config = m_previous;
  }

  /** The nodes of a worldmap as the live worldmap would hand them over. */
  static std::vector<records::LevelRecord> nodes(bool yeti_solved)
  {
    return {lvl("yeti_boss.stl", yeti_solved), lvl("other.stl", false)};
  }

  Config m_config;
  Config* m_previous = nullptr;
};

TEST_F(AchievementsRuntimeTest, a_backflip_unlocks_once_and_queues_one_toast)
{
  EXPECT_FALSE(is_unlocked(BACKFLIP));
  note_backflip();
  EXPECT_TRUE(is_unlocked(BACKFLIP));
  EXPECT_EQ(current().counters.backflips, 1);
  ASSERT_EQ(pending_toast_titles().size(), 1u);
  EXPECT_EQ(pending_toast_titles()[0], definition(BACKFLIP).title);

  note_backflip();
  EXPECT_EQ(current().counters.backflips, 2);
  EXPECT_EQ(pending_toast_titles().size(), 1u); // no second toast
}

TEST_F(AchievementsRuntimeTest, data_is_kept_per_profile)
{
  note_backflip();
  g_config->profile = 5;
  EXPECT_FALSE(is_unlocked(BACKFLIP));
  EXPECT_EQ(unlocked_count(), 0);
  g_config->profile = 4;
  EXPECT_TRUE(is_unlocked(BACKFLIP));
  EXPECT_EQ(unlocked_count(), 1);
}

TEST_F(AchievementsRuntimeTest, fifty_buttjumps)
{
  for (int i = 0; i < BUTTJUMP_GOAL - 1; ++i)
    note_buttjump_bounce();
  EXPECT_FALSE(is_unlocked(BUTTJUMPS));
  note_buttjump_bounce();
  EXPECT_TRUE(is_unlocked(BUTTJUMPS));
  EXPECT_EQ(current().counters.buttjumps, BUTTJUMP_GOAL);
}

TEST_F(AchievementsRuntimeTest, finishing_a_level_updates_coins_and_the_story_flags)
{
  note_worldmap_level_finished("/levels/world1/worldmap.stwm", nodes(true), 40, 90.0f);
  EXPECT_TRUE(is_unlocked(BEAT_YETI));
  EXPECT_EQ(current().counters.coins, 40);
  EXPECT_FALSE(is_unlocked(BEAT_GHOST_TREE));

  // Negative gains (a worse run) never take coins away.
  note_worldmap_level_finished("/levels/world1/worldmap.stwm", nodes(true), -5, 90.0f);
  EXPECT_EQ(current().counters.coins, 40);
}

TEST_F(AchievementsRuntimeTest, a_level_finished_without_a_hit_counts_but_a_hit_spoils_it)
{
  note_worldmap_level_finished("/levels/world1/worldmap.stwm", nodes(false), 0, 60.0f);
  EXPECT_TRUE(is_unlocked(HITLESS));
  EXPECT_EQ(current().counters.hitless_levels, 1);

  note_level_started();
  note_player_hit();
  note_worldmap_level_finished("/levels/world1/worldmap.stwm", nodes(false), 0, 60.0f);
  EXPECT_EQ(current().counters.hitless_levels, 1);

  // Starting the level again forgets the hit.
  note_level_started();
  note_worldmap_level_finished("/levels/world1/worldmap.stwm", nodes(false), 0, 60.0f);
  EXPECT_EQ(current().counters.hitless_levels, 2);
}

TEST_F(AchievementsRuntimeTest, a_cutscene_sized_visit_is_not_a_hitless_clear)
{
  note_worldmap_level_finished("/levels/world3/worldmap.stwm", {cutscene("tropics_arrival.stl", true)}, 0,
                               MIN_HITLESS_SECONDS - 1.0f);
  EXPECT_FALSE(is_unlocked(HITLESS));
  note_worldmap_level_finished("/levels/world3/worldmap.stwm", {cutscene("tropics_arrival.stl", true)}, 0,
                               MIN_HITLESS_SECONDS);
  EXPECT_TRUE(is_unlocked(HITLESS));
}

TEST_F(AchievementsRuntimeTest, reconcile_turns_old_progress_into_one_summary_toast)
{
  records::Data data;
  data.worlds = {
    world("world1", {lvl("yeti_boss.stl", true)}),
    world("world2", {lvl("ghosttree_boss.stl", true)}),
    world("world3", {cutscene("midway_note.stl", true), cutscene("nolok_finale.stl", true)}),
  };
  reconcile(data);
  EXPECT_TRUE(is_unlocked(BEAT_YETI));
  EXPECT_TRUE(is_unlocked(BEAT_GHOST_TREE));
  EXPECT_TRUE(is_unlocked(FINISH_STORY));
  EXPECT_TRUE(is_unlocked(FISHCRUMBS));
  ASSERT_EQ(pending_toast_titles().size(), 1u); // a parade of four would be noise

  // A second pass changes nothing.
  clear_toasts();
  reconcile(data);
  EXPECT_TRUE(pending_toast_titles().empty());
}

TEST_F(AchievementsRuntimeTest, reconcile_with_no_save_unlocks_nothing)
{
  reconcile(records::Data{});
  EXPECT_EQ(unlocked_count(), 0);
  EXPECT_TRUE(pending_toast_titles().empty());
}
