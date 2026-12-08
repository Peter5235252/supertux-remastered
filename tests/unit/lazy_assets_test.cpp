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

#include <gtest/gtest.h>

#include <string>

#include "util/lazy_assets.hpp"

namespace {

const char* MANIFEST =
  "supertux-assets-manifest 1\n"
  "bulk\timages/creatures/mr_bomb/mr_bomb.sprite\t812\n"
  "bulk\tlevels/world1/01 - Welcome to Antarctica.stl\t5120\n"
  "lazy\tmusic/antarctic/chipdisko.ogg\t4096000\n"
  "lazy\tlocale/de.po\t90000\n"
  "lazy\tlocale/fr.po\t88000\n"
  "dep\tmusic/antarctic/chipdisko.music\tmusic/antarctic/chipdisko.ogg\n";

} // namespace

TEST(LazyAssetsTest, normalize)
{
  EXPECT_EQ(LazyAssets::normalize("music/a.ogg"), "music/a.ogg");
  EXPECT_EQ(LazyAssets::normalize("/music/a.ogg"), "music/a.ogg");
  EXPECT_EQ(LazyAssets::normalize("./music//a.ogg"), "music/a.ogg");
  EXPECT_EQ(LazyAssets::normalize("music/x/../a.ogg"), "music/a.ogg");
  EXPECT_EQ(LazyAssets::normalize("../../a.ogg"), "a.ogg");
  EXPECT_EQ(LazyAssets::normalize("music\\a.ogg"), "music/a.ogg");
  EXPECT_EQ(LazyAssets::normalize(""), "");
  EXPECT_EQ(LazyAssets::normalize("/"), "");
}

TEST(LazyAssetsTest, parse_and_find)
{
  LazyAssets assets;
  ASSERT_TRUE(assets.parse(MANIFEST));
  EXPECT_EQ(assets.size(), 5u);

  const auto* sprite = assets.find("images/creatures/mr_bomb/mr_bomb.sprite");
  ASSERT_NE(sprite, nullptr);
  EXPECT_EQ(sprite->tier, LazyAssets::Tier::BULK);
  EXPECT_EQ(sprite->size, 812u);

  const auto* music = assets.find("/music/antarctic/./chipdisko.ogg");
  ASSERT_NE(music, nullptr);
  EXPECT_EQ(music->tier, LazyAssets::Tier::LAZY);
  EXPECT_EQ(music->size, 4096000u);

  // Spaces in names survive; unknown and core files are not listed.
  EXPECT_NE(assets.find("levels/world1/01 - Welcome to Antarctica.stl"), nullptr);
  EXPECT_EQ(assets.find("images/engine/menu/logo.png"), nullptr);
  EXPECT_EQ(assets.find(""), nullptr);
}

TEST(LazyAssetsTest, dependency)
{
  LazyAssets assets;
  ASSERT_TRUE(assets.parse(MANIFEST));
  const std::string* needs = assets.dependency("music/antarctic/chipdisko.music");
  ASSERT_NE(needs, nullptr);
  EXPECT_EQ(*needs, "music/antarctic/chipdisko.ogg");
  EXPECT_EQ(assets.dependency("music/antarctic/other.music"), nullptr);
}

TEST(LazyAssetsTest, list_prefix_only_lists_lazy_files)
{
  LazyAssets assets;
  ASSERT_TRUE(assets.parse(MANIFEST));
  const auto locales = assets.list_prefix("locale/");
  ASSERT_EQ(locales.size(), 2u);
  EXPECT_EQ(locales[0], "locale/de.po");
  EXPECT_EQ(locales[1], "locale/fr.po");
  EXPECT_TRUE(assets.list_prefix("levels/").empty());  // bulk, not lazy
}

TEST(LazyAssetsTest, rejects_bad_header_and_skips_bad_lines)
{
  LazyAssets assets;
  EXPECT_FALSE(assets.parse(""));
  EXPECT_FALSE(assets.parse("not a manifest\nlazy\ta\t1\n"));
  EXPECT_TRUE(assets.empty());

  ASSERT_TRUE(assets.parse(
    "supertux-assets-manifest 1\r\n"
    "# comment\r\n"
    "\r\n"
    "lazy\tgood.ogg\t10\r\n"
    "lazy\tbad-size.ogg\tabc\n"
    "lazy\ttoo\tmany\tfields\n"
    "mystery\tx\t1\n"
    "lazy\t\t5\n"));
  EXPECT_EQ(assets.size(), 1u);
  EXPECT_NE(assets.find("good.ogg"), nullptr);
}

TEST(LazyAssetsTest, parse_replaces_previous_contents)
{
  LazyAssets assets;
  ASSERT_TRUE(assets.parse(MANIFEST));
  ASSERT_TRUE(assets.parse("supertux-assets-manifest 1\nlazy\tonly.ogg\t1\n"));
  EXPECT_EQ(assets.size(), 1u);
  EXPECT_EQ(assets.find("locale/de.po"), nullptr);
  EXPECT_EQ(assets.dependency("music/antarctic/chipdisko.music"), nullptr);
}
