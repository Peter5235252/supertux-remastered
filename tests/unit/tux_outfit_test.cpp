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

// What Tux wears: the hat setting and the date check, the color palette and its unlock rules,
// the config round trip, the recolor of a sprite's pixels, and the table the hat is placed with.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>
#include <sstream>

#include <SDL3/SDL.h>

#include "object/tux_hat.hpp"
#include "supertux/achievements.hpp"
#include "supertux/gameconfig.hpp"
#include "supertux/globals.hpp"
#include "supertux/tux_outfit.hpp"
#include "util/reader_collection.hpp"
#include "util/reader_document.hpp"
#include "util/reader_mapping.hpp"
#include "util/writer.hpp"
#include "video/recolor.hpp"

namespace fs = std::filesystem;
using namespace outfit;

namespace {

const std::set<std::string> NOTHING;

std::set<std::string> unlocked_by(std::initializer_list<achievements::Id> ids)
{
  std::set<std::string> keys;
  for (achievements::Id id : ids)
    keys.insert(achievements::key(id));
  return keys;
}

} // namespace

// ---- the hat setting and the date ----

TEST(TuxOutfitTest, hat_settings_parse_from_their_keys)
{
  EXPECT_EQ(hat_from_key("auto"), HatSetting::AUTO);
  EXPECT_EQ(hat_from_key("always"), HatSetting::ALWAYS);
  EXPECT_EQ(hat_from_key("never"), HatSetting::NEVER);
  EXPECT_FALSE(hat_from_key("sometimes").has_value());
  EXPECT_FALSE(hat_from_key("").has_value());
  EXPECT_FALSE(hat_from_key("Always").has_value()); // keys are exact
  for (int i = 0; i < HAT_SETTING_COUNT; ++i)
    EXPECT_EQ(hat_from_key(hat_key(static_cast<HatSetting>(i))), static_cast<HatSetting>(i));
}

TEST(TuxOutfitTest, unknown_hat_text_falls_back_to_auto)
{
  EXPECT_EQ(hat_from_key_or_default("whenever"), HatSetting::AUTO);
  EXPECT_EQ(hat_from_key_or_default(""), HatSetting::AUTO);
  EXPECT_EQ(hat_from_key_or_default("never"), HatSetting::NEVER);
}

TEST(TuxOutfitTest, the_season_is_december_sixth_to_thirty_first_like_the_title_screen)
{
  // Months count from 0 like std::tm: 11 is December.
  EXPECT_FALSE(is_santa_season(11, 1));
  EXPECT_FALSE(is_santa_season(11, 5));
  EXPECT_TRUE(is_santa_season(11, 6));
  EXPECT_TRUE(is_santa_season(11, 25));
  EXPECT_TRUE(is_santa_season(11, 31));
  EXPECT_FALSE(is_santa_season(0, 1));   // January 1st
  EXPECT_FALSE(is_santa_season(0, 20));
  EXPECT_FALSE(is_santa_season(10, 30)); // November 30th
  EXPECT_FALSE(is_santa_season(5, 15));  // mid June, the same day of the month as a December day
  for (int month = 0; month < 11; ++month)
    for (int day = 1; day <= 31; ++day)
      EXPECT_FALSE(is_santa_season(month, day)) << month << "/" << day;
}

TEST(TuxOutfitTest, the_hat_follows_the_setting_and_only_auto_looks_at_the_date)
{
  for (bool season : {false, true})
  {
    EXPECT_TRUE(hat_worn(HatSetting::ALWAYS, season));
    EXPECT_FALSE(hat_worn(HatSetting::NEVER, season));
  }
  EXPECT_TRUE(hat_worn(HatSetting::AUTO, true));
  EXPECT_FALSE(hat_worn(HatSetting::AUTO, false));
}

// ---- the colors ----

TEST(TuxOutfitTest, the_palette_starts_with_a_plain_classic_and_has_unique_keys)
{
  const auto& palette = colors();
  ASSERT_GE(palette.size(), 5u); // Classic plus at least four more
  ASSERT_LE(palette.size(), 7u); // Classic plus at most six more
  EXPECT_STREQ(palette.front().key, DEFAULT_COLOR);
  EXPECT_TRUE(palette.front().recolor.is_identity());
  EXPECT_FALSE(palette.front().unlock.has_value());

  std::set<std::string> keys;
  for (const ColorDef& color : palette)
  {
    EXPECT_TRUE(keys.insert(color.key).second) << "duplicate key " << color.key;
    EXPECT_EQ(find_color(color.key), &color);
    EXPECT_FALSE(color_name(color).empty());
    EXPECT_FALSE(color_quip(color).empty());
    if (color.unlock)
    {
      EXPECT_LT(*color.unlock, achievements::COUNT);
      EXPECT_FALSE(color_unlock_hint(color).empty()) << color.key;
    }
    else
    {
      EXPECT_TRUE(color_unlock_hint(color).empty());
    }
    EXPECT_GE(color.recolor.hue, 0);
    EXPECT_LT(color.recolor.hue, 360);
  }
  EXPECT_EQ(find_color("plaid"), nullptr);
}

TEST(TuxOutfitTest, at_least_two_colors_are_open_from_the_start_and_each_other_needs_an_achievement)
{
  EXPECT_GE(unlocked_color_count(NOTHING, false), 2);
  int gated = 0;
  std::set<int> achievements_used;
  for (const ColorDef& color : colors())
  {
    EXPECT_EQ(is_color_unlocked(color, NOTHING, false), !color.unlock.has_value()) << color.key;
    if (color.unlock)
    {
      ++gated;
      EXPECT_TRUE(achievements_used.insert(*color.unlock).second) << "two colors share an achievement";
    }
  }
  EXPECT_GE(gated, 4);
}

TEST(TuxOutfitTest, finishing_the_story_and_the_vault_unlock_their_colors)
{
  const ColorDef* twilight = find_color("twilight");
  const ColorDef* retro = find_color("classic_01");
  ASSERT_NE(twilight, nullptr);
  ASSERT_NE(retro, nullptr);
  EXPECT_EQ(twilight->unlock, achievements::FINISH_STORY);
  EXPECT_EQ(retro->unlock, achievements::VAULT_FINISHED);

  EXPECT_FALSE(is_color_unlocked(*twilight, NOTHING, false));
  EXPECT_TRUE(is_color_unlocked(*twilight, unlocked_by({achievements::FINISH_STORY}), false));
  EXPECT_FALSE(is_color_unlocked(*twilight, unlocked_by({achievements::VAULT_FINISHED}), false));
  EXPECT_FALSE(is_color_unlocked(*retro, unlocked_by({achievements::FINISH_STORY}), false));
  EXPECT_TRUE(is_color_unlocked(*retro, unlocked_by({achievements::VAULT_FINISHED}), false));
}

TEST(TuxOutfitTest, developer_mode_opens_every_color)
{
  EXPECT_EQ(unlocked_color_count(NOTHING, true), static_cast<int>(colors().size()));
  for (const ColorDef& color : colors())
    EXPECT_TRUE(is_color_unlocked(color, NOTHING, true));
}

TEST(TuxOutfitTest, a_locked_or_unknown_choice_shows_as_classic)
{
  EXPECT_STREQ(usable_color("berry", NOTHING, false).key, "classic");
  EXPECT_STREQ(usable_color("berry", unlocked_by({achievements::BACKFLIP}), false).key, "berry");
  EXPECT_STREQ(usable_color("glacier", NOTHING, false).key, "glacier"); // open from the start
  EXPECT_STREQ(usable_color("plaid", NOTHING, false).key, "classic");
  EXPECT_STREQ(usable_color("", NOTHING, false).key, "classic");
}

TEST(TuxOutfitTest, the_sprite_file_carries_the_recolor_only_for_a_color_that_changes_something)
{
  EXPECT_EQ(tux_sprite_file(*find_color("classic")), TUX_SPRITE_FILE);
  const std::string glacier = tux_sprite_file(*find_color("glacier"));
  EXPECT_EQ(glacier.rfind(TUX_SPRITE_FILE, 0), 0u);
  std::string base;
  Recolor parsed;
  ASSERT_TRUE(recolor::split_fragment(glacier, base, parsed));
  EXPECT_EQ(base, TUX_SPRITE_FILE);
  EXPECT_EQ(parsed, find_color("glacier")->recolor);
}

// ---- storage ----

TEST(TuxOutfitTest, the_store_round_trips_through_the_config_format)
{
  Store store;
  store[1] = Choice{"always", "berry"};
  store[2] = Choice{"never", "classic"};
  store[4] = Choice{}; // the default look: not written

  std::ostringstream out;
  {
    Writer writer(out);
    writer.start_list("supertux-config");
    writer.start_list("wardrobe");
    write_store(writer, store);
    writer.end_list("wardrobe");
    writer.end_list("supertux-config");
  }
  auto doc = ReaderDocument::from_string(out.str(), "config");
  auto mapping = doc.get_root().get_mapping();
  std::optional<ReaderCollection> section;
  ASSERT_TRUE(mapping.get("wardrobe", section));
  Store back;
  read_store(*section, back);
  ASSERT_EQ(back.size(), 2u);
  EXPECT_EQ(back[1].hat, "always");
  EXPECT_EQ(back[1].color, "berry");
  EXPECT_EQ(back[2].hat, "never");
  EXPECT_EQ(back[2].color, "classic");
  EXPECT_EQ(back.count(4), 0u);
}

TEST(TuxOutfitTest, an_untouched_profile_writes_nothing)
{
  Store store;
  store[1] = Choice{};
  std::ostringstream out;
  {
    Writer writer(out);
    write_store(writer, store);
  }
  EXPECT_EQ(out.str(), "");
}

TEST(TuxOutfitTest, damaged_or_newer_text_reads_without_trouble)
{
  auto doc = ReaderDocument::from_string(
    "(supertux-config (wardrobe"
    " (profile (id 1) (hat \"sometimes\") (color \"rainbow\"))"   // unknown hat: Auto; unknown color kept
    " (profile (id 2) (color \"\"))"                              // empty color: Classic
    " (profile (hat \"never\"))"                                  // no id: skipped
    " (something-else (id 5))))", "config");
  auto mapping = doc.get_root().get_mapping();
  std::optional<ReaderCollection> section;
  ASSERT_TRUE(mapping.get("wardrobe", section));
  Store back;
  read_store(*section, back);
  ASSERT_EQ(back.size(), 2u);
  EXPECT_EQ(back[1].hat, "auto");
  EXPECT_EQ(back[1].color, "rainbow");
  EXPECT_EQ(back[2].hat, "auto");
  EXPECT_EQ(back[2].color, "classic");
  // The unknown color is shown as Classic until a version that knows it comes along.
  EXPECT_STREQ(usable_color(back[1].color, NOTHING, false).key, "classic");
}

TEST(TuxOutfitTest, a_config_without_the_section_leaves_the_defaults)
{
  auto doc = ReaderDocument::from_string("(supertux-config (profile 1))", "config");
  auto mapping = doc.get_root().get_mapping();
  std::optional<ReaderCollection> section;
  EXPECT_FALSE(mapping.get("wardrobe", section));
  EXPECT_TRUE(Store().empty());
  EXPECT_TRUE(Choice().is_default());
}

class TuxOutfitRuntimeTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    m_previous = g_config;
    g_config = &m_config;
    g_config->profile = 12;
    set_saving_enabled(false); // do not write a config file from the tests
    achievements::set_saving_enabled(false);
  }

  void TearDown() override
  {
    achievements::set_saving_enabled(true);
    set_saving_enabled(true);
    g_config = m_previous;
  }

private:
  Config m_config;
  Config* m_previous = nullptr;
};

TEST_F(TuxOutfitRuntimeTest, a_fresh_profile_is_on_auto_and_classic)
{
  EXPECT_EQ(current_hat_setting(), HatSetting::AUTO);
  EXPECT_STREQ(current_color().key, "classic");
  EXPECT_EQ(unlocked_count(), unlocked_color_count(NOTHING, false));
}

TEST_F(TuxOutfitRuntimeTest, the_choice_is_kept_per_profile)
{
  set_hat_setting(HatSetting::NEVER);
  EXPECT_TRUE(set_color("glacier"));
  EXPECT_EQ(current_hat_setting(), HatSetting::NEVER);
  EXPECT_STREQ(current_color().key, "glacier");

  g_config->profile = 13;
  EXPECT_EQ(current_hat_setting(), HatSetting::AUTO);
  EXPECT_STREQ(current_color().key, "classic");

  g_config->profile = 12;
  EXPECT_EQ(current_hat_setting(), HatSetting::NEVER);
  EXPECT_STREQ(current_color().key, "glacier");
}

TEST_F(TuxOutfitRuntimeTest, a_locked_color_cannot_be_chosen_until_its_achievement_is_earned)
{
  EXPECT_FALSE(set_color("twilight"));
  EXPECT_STREQ(current_color().key, "classic");
  EXPECT_FALSE(set_color("plaid"));

  achievements::current().unlocked.insert(achievements::key(achievements::FINISH_STORY));
  EXPECT_TRUE(set_color("twilight"));
  EXPECT_STREQ(current_color().key, "twilight");
  EXPECT_EQ(unlocked_count(), unlocked_color_count(NOTHING, false) + 1);
}

TEST_F(TuxOutfitRuntimeTest, a_stored_color_that_is_no_longer_unlocked_shows_as_classic)
{
  current().color = "meadow"; // as if read from a config of another save
  EXPECT_STREQ(current_color().key, "classic");
  achievements::current().unlocked.insert(achievements::key(achievements::BEAT_GHOST_TREE));
  EXPECT_STREQ(current_color().key, "meadow");
}

TEST_F(TuxOutfitRuntimeTest, the_hat_setting_decides_when_the_date_does_not)
{
  set_hat_setting(HatSetting::ALWAYS);
  EXPECT_TRUE(hat_worn_now());
  set_hat_setting(HatSetting::NEVER);
  g_config->christmas_mode = true; // the forced Christmas switch does not override an explicit Never
  EXPECT_FALSE(hat_worn_now());
  set_hat_setting(HatSetting::AUTO);
  EXPECT_TRUE(hat_worn_now()); // Auto follows the title screen's check, which the forced switch turns on
}

// ---- the recolor ----

namespace {

struct Rgb { unsigned char r, g, b; };

Rgb recolored(const Recolor& recolor, Rgb in)
{
  recolor::pixel(recolor, in.r, in.g, in.b);
  return in;
}

float hue_of(Rgb c)
{
  const float r = c.r / 255.0f, g = c.g / 255.0f, b = c.b / 255.0f;
  const float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
  if (d <= 0.0f) return 0.0f;
  float h = mx == r ? std::fmod((g - b) / d, 6.0f) : (mx == g ? (b - r) / d + 2.0f : (r - g) / d + 4.0f);
  h *= 60.0f;
  return h < 0 ? h + 360.0f : h;
}

const Recolor BLUE{205, 600, 1800, 0};
const Rgb BODY{70, 70, 80};       // Tux's dark gray body
const Rgb BELLY{245, 245, 250};   // belly and eye white
const Rgb BEAK{255, 190, 20};     // beak and feet orange
const Rgb OUTLINE{8, 8, 12};

} // namespace

TEST(RecolorTest, the_body_changes_color_and_gets_brighter)
{
  const Rgb out = recolored(BLUE, BODY);
  EXPECT_GT(out.b, out.r); // bluish now
  EXPECT_NEAR(hue_of(out), 205.0f, 12.0f);
  EXPECT_GT(std::max({out.r, out.g, out.b}), 80);
}

TEST(RecolorTest, belly_eyes_and_beak_are_left_alone)
{
  for (Rgb untouched : {BELLY, BEAK, Rgb{255, 255, 255}, Rgb{250, 215, 60}})
  {
    const Rgb out = recolored(BLUE, untouched);
    EXPECT_EQ(out.r, untouched.r);
    EXPECT_EQ(out.g, untouched.g);
    EXPECT_EQ(out.b, untouched.b);
  }
}

TEST(RecolorTest, the_black_outline_stays_black)
{
  const Rgb out = recolored(BLUE, OUTLINE);
  EXPECT_LT(std::max({out.r, out.g, out.b}), 40);
}

TEST(RecolorTest, an_identity_recolor_changes_nothing)
{
  const Recolor none;
  EXPECT_TRUE(none.is_identity());
  for (Rgb c : {BODY, BELLY, BEAK, OUTLINE})
  {
    const Rgb out = recolored(none, c);
    EXPECT_EQ(out.r, c.r);
    EXPECT_EQ(out.g, c.g);
    EXPECT_EQ(out.b, c.b);
  }
}

TEST(RecolorTest, the_accent_shift_turns_beak_and_feet_toward_yellow_and_leaves_the_body_neutral)
{
  const Recolor retro{0, 0, 600, 14};
  const Rgb beak = recolored(retro, BEAK);
  EXPECT_GT(hue_of(beak), hue_of(BEAK) + 8.0f);
  const Rgb body = recolored(retro, BODY);
  EXPECT_NEAR(static_cast<int>(body.r), static_cast<int>(body.b), 3); // no color cast, just darker
  EXPECT_LT(body.r, BODY.r);
  const Rgb belly = recolored(retro, BELLY);
  EXPECT_EQ(belly.r, BELLY.r);
}

TEST(RecolorTest, the_fragment_round_trips_and_bad_ones_are_refused)
{
  const Recolor r{328, 520, 1800, -7};
  const std::string name = recolor::append_fragment("images/creatures/tux/big/walk-0.png", r);
  std::string base;
  Recolor back;
  ASSERT_TRUE(recolor::split_fragment(name, base, back));
  EXPECT_EQ(base, "images/creatures/tux/big/walk-0.png");
  EXPECT_EQ(back, r);
  EXPECT_EQ(recolor::fragment_of(name), recolor::make_fragment(r));
  EXPECT_EQ(recolor::fragment_of("plain.png"), "");
  EXPECT_EQ(recolor::append_fragment("plain.png", Recolor()), "plain.png");

  for (const char* bad : {"a.png", "a.png#recolor=", "a.png#recolor=1,2,3", "a.png#recolor=x,y,z,w", "a.png#recolor=1,2,3,4,5"})
  {
    std::string b = "untouched";
    Recolor rc{9, 9, 9, 9};
    EXPECT_FALSE(recolor::split_fragment(bad, b, rc)) << bad;
    EXPECT_EQ(b, "untouched");
    EXPECT_EQ(rc.hue, 9);
  }

  // Out-of-range numbers are clamped rather than trusted.
  ASSERT_TRUE(recolor::split_fragment("a.png#recolor=725,5000,0,999", base, back));
  EXPECT_EQ(back.hue, 5);
  EXPECT_EQ(back.saturation, 1000);
  EXPECT_EQ(back.gain, 100);
  EXPECT_EQ(back.accent_shift, 180);
}

TEST(RecolorTest, applying_to_a_surface_skips_transparent_pixels_and_converts_formats)
{
  SDL_Surface* surface = SDL_CreateSurface(3, 1, SDL_PIXELFORMAT_ARGB8888);
  ASSERT_NE(surface, nullptr);
  auto* pixels = static_cast<Uint32*>(surface->pixels);
  pixels[0] = 0xFF000000u | (70u << 16) | (70u << 8) | 80u; // opaque body
  pixels[1] = 0x00000000u | (70u << 16) | (70u << 8) | 80u; // fully transparent: left as it is
  pixels[2] = 0xFF000000u | (245u << 16) | (245u << 8) | 250u; // belly
  recolor::apply(surface, BLUE);
  ASSERT_EQ(surface->format, SDL_PIXELFORMAT_RGBA32);
  const unsigned char* bytes = static_cast<const unsigned char*>(surface->pixels);
  EXPECT_GT(bytes[2], bytes[0]);          // the body went blue
  EXPECT_EQ(bytes[3], 255);
  EXPECT_EQ(bytes[7], 0);                 // alpha kept
  EXPECT_EQ(bytes[4], 70);                // transparent pixel untouched
  EXPECT_EQ(bytes[8], 245);               // belly untouched
  SDL_DestroySurface(surface);
}

// ---- where the hat goes ----

namespace {

std::set<std::string> frames_on_disk(const char* dir)
{
  std::set<std::string> frames;
  for (const auto& entry : fs::directory_iterator(fs::path(SUPERTUX_GAME_DATA_DIR) / "images/creatures/tux" / dir))
    if (entry.path().extension() == ".png")
      frames.insert(std::string(dir) + "/" + entry.path().filename().string());
  return frames;
}

} // namespace

TEST(TuxHatTest, every_tux_frame_has_an_entry_in_the_table)
{
  int hidden = 0;
  int total = 0;
  for (const char* dir : {"big", "small"})
  {
    for (const std::string& frame : frames_on_disk(dir))
    {
      ++total;
      const int mode = TuxHat::anchor_mode(frame);
      EXPECT_NE(mode, -1) << frame << " is not in tux_hat_anchors.inc (run tools/tux_hat_anchors.py)";
      if (mode == 0)
        ++hidden;
    }
  }
  EXPECT_GT(total, 200);
  // Hiding is the exception: only tumbling, growing and game-over frames lack a head to put the hat on.
  EXPECT_LT(hidden, total / 4);
  EXPECT_EQ(TuxHat::anchor_mode("big/not-a-frame.png"), -1);
}

TEST(TuxHatTest, the_plain_poses_all_wear_the_hat_and_the_tumbling_ones_do_not)
{
  for (const char* pose : {"stand", "walk", "run", "jump", "skid", "swim", "slide", "crawl", "duck", "idle", "scratch", "kick", "walljump", "buttjump"})
  {
    for (const char* dir : {"big", "small"})
    {
      for (int i = 0; i < 12; ++i)
      {
        const std::string frame = std::string(dir) + "/" + pose + "-" + std::to_string(i) + ".png";
        if (!fs::exists(fs::path(SUPERTUX_GAME_DATA_DIR) / "images/creatures/tux" / frame))
          continue;
        if (std::string(pose) == "buttjump" && (i == 6 || i == 7))
          EXPECT_EQ(TuxHat::anchor_mode(frame), 0) << frame; // curled up in the air
        else
          EXPECT_GT(TuxHat::anchor_mode(frame), 0) << frame;
      }
    }
  }
  EXPECT_EQ(TuxHat::anchor_mode("images/creatures/tux/big/backflip-2.png"), 0);
  EXPECT_EQ(TuxHat::anchor_mode("images/creatures/tux/small/grow-3.png"), 0);
  EXPECT_EQ(TuxHat::anchor_mode("images/creatures/tux/small/gameover-0.png"), 0);
  EXPECT_EQ(TuxHat::anchor_mode("images/creatures/tux/big/climb-0.png"), 2); // the back view gets the back hat
  // A recolored sprite's frame is found by its plain name.
  EXPECT_EQ(TuxHat::anchor_mode("images/creatures/tux/big/walk-0.png#recolor=205,600,1800,0"), 1);
}

TEST(TuxHatTest, anchors_lie_on_the_picture_and_in_its_upper_part_for_upright_poses)
{
  for (const char* dir : {"big", "small"})
  {
    for (const std::string& frame : frames_on_disk(dir))
    {
      const auto anchor = TuxHat::anchor_position(frame);
      if (!anchor)
        continue;
      EXPECT_GT(anchor->x, 0.0f) << frame;
      EXPECT_LT(anchor->x, 100.0f) << frame;
      EXPECT_GT(anchor->y, 0.0f) << frame;
      EXPECT_LT(anchor->y, 80.0f) << frame;
    }
  }
  // Standing: the eye is in the top third of the 80 pixel tall big frame.
  const auto stand = TuxHat::anchor_position("big/stand-0.png");
  ASSERT_TRUE(stand.has_value());
  EXPECT_LT(stand->y, 30.0f);
}
