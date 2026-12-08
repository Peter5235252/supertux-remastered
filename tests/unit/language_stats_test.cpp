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

#include <fstream>
#include <sstream>
#include <string>

#include "supertux/menu/language_stats.hpp"

using namespace language_stats;

namespace {
const char* HEADER =
  "# comment\nmsgid \"\"\nmsgstr \"\"\n\"Project-Id-Version: SuperTux\\n\"\n\"Language: de\\n\"\n\n";
}

TEST(LanguageStatsTest, empty_and_header_only)
{
  EXPECT_EQ(count_po("").total, 0);
  EXPECT_EQ(count_po("").percent(), 0);
  Completion c = count_po(HEADER);
  EXPECT_EQ(c.total, 0);
  EXPECT_EQ(c.percent(), 0);
}

TEST(LanguageStatsTest, translated_vs_untranslated)
{
  std::string po = std::string(HEADER) +
    "#: a.cpp:1\nmsgid \"Yes\"\nmsgstr \"Ja\"\n\n"
    "msgid \"No\"\nmsgstr \"\"\n\n"
    "msgid \"Maybe\"\nmsgstr \"Vielleicht\"\n\n"
    "msgid \"Never\"\nmsgstr \"\"\n";
  Completion c = count_po(po);
  EXPECT_EQ(c.total, 4);
  EXPECT_EQ(c.translated, 2);
  EXPECT_EQ(c.percent(), 50);
}

TEST(LanguageStatsTest, fuzzy_counts_as_untranslated)
{
  std::string po = std::string(HEADER) +
    "#, fuzzy\nmsgid \"A\"\nmsgstr \"Aa\"\n\n"
    "#: x.cpp:3\n#, c-format, fuzzy\nmsgid \"B %d\"\nmsgstr \"Bb %d\"\n\n"
    "msgid \"C\"\nmsgstr \"Cc\"\n";
  Completion c = count_po(po);
  EXPECT_EQ(c.total, 3);
  EXPECT_EQ(c.translated, 1);
  EXPECT_EQ(c.percent(), 33); // rounded down
}

TEST(LanguageStatsTest, multiline_strings_plurals_context_and_obsolete)
{
  std::string po = std::string(HEADER) +
    // multi-line msgid, translation on continuation lines only
    "msgid \"\"\n\"Long \"\n\"text\"\nmsgstr \"\"\n\"Langer \"\n\"Text\"\n\n"
    // multi-line msgstr that is empty
    "msgid \"Other\"\nmsgstr \"\"\n\"\"\n\n"
    // plural: msgstr[0] decides
    "msgid \"One\"\nmsgid_plural \"Many\"\nmsgstr[0] \"Eins\"\nmsgstr[1] \"\"\n\n"
    "msgid \"Two\"\nmsgid_plural \"Twos\"\nmsgstr[0] \"\"\nmsgstr[1] \"Zwei\"\n\n"
    // context with empty msgid is a real entry, not a header
    "msgctxt \"menu\"\nmsgid \"\"\nmsgstr \"Leer\"\n\n"
    // obsolete entries are ignored
    "#~ msgid \"Old\"\n#~ msgstr \"Alt\"\n";
  Completion c = count_po(po);
  EXPECT_EQ(c.total, 5);
  EXPECT_EQ(c.translated, 3);
  EXPECT_EQ(c.percent(), 60);
}

TEST(LanguageStatsTest, windows_line_endings_and_no_trailing_newline)
{
  std::string po = "msgid \"\"\r\nmsgstr \"\"\r\n\r\nmsgid \"A\"\r\nmsgstr \"B\"";
  Completion c = count_po(po);
  EXPECT_EQ(c.total, 1);
  EXPECT_EQ(c.translated, 1);
  EXPECT_EQ(c.percent(), 100);
}

TEST(LanguageStatsTest, shipped_po_file_is_consistent)
{
  std::ifstream in(std::string(SUPERTUX_GAME_DATA_DIR) + "/locale/de.po", std::ios::binary);
  ASSERT_TRUE(in.good());
  std::stringstream ss;
  ss << in.rdbuf();
  Completion c = count_po(ss.str());
  EXPECT_GT(c.total, 500);
  EXPECT_LE(c.translated, c.total);
  EXPECT_GT(c.percent(), 50);
  EXPECT_LE(c.percent(), 100);
}

TEST(LanguageStatsTest, visibility_threshold)
{
  EXPECT_TRUE(is_visible(50, false, false));
  EXPECT_TRUE(is_visible(100, false, false));
  EXPECT_FALSE(is_visible(49, false, false));
  EXPECT_FALSE(is_visible(0, false, false));
  EXPECT_TRUE(is_visible(49, false, true));     // "Show all languages"
  EXPECT_TRUE(is_visible(0, true, false));      // the selected language is always shown
  EXPECT_FALSE(is_visible(60, false, false, 70)); // custom threshold
  EXPECT_TRUE(is_visible(70, false, false, 70));
}
