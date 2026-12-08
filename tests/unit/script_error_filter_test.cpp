//  SuperTux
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

#include "squirrel/script_error_filter.hpp"

TEST(ScriptErrorFilterTest, first_message_is_shown)
{
  ScriptErrorFilter filter;
  int suppressed = -1;
  EXPECT_TRUE(filter.should_emit("boom", 0.0, suppressed));
  EXPECT_EQ(suppressed, 0);
}

TEST(ScriptErrorFilterTest, identical_repeats_are_suppressed_then_reported)
{
  ScriptErrorFilter filter;
  int suppressed = 0;
  EXPECT_TRUE(filter.should_emit("boom", 0.0, suppressed));
  for (int i = 1; i <= 100; ++i)
    EXPECT_FALSE(filter.should_emit("boom", i * 0.016, suppressed));

  EXPECT_TRUE(filter.should_emit("boom", ScriptErrorFilter::MIN_INTERVAL_SEC + 1.0, suppressed));
  EXPECT_EQ(suppressed, 100);

  // Counter was reset.
  EXPECT_FALSE(filter.should_emit("boom", ScriptErrorFilter::MIN_INTERVAL_SEC + 1.5, suppressed));
  EXPECT_TRUE(filter.should_emit("boom", 2 * ScriptErrorFilter::MIN_INTERVAL_SEC + 2.0, suppressed));
  EXPECT_EQ(suppressed, 1);
}

TEST(ScriptErrorFilterTest, different_messages_are_independent)
{
  ScriptErrorFilter filter;
  int suppressed = 0;
  EXPECT_TRUE(filter.should_emit("a", 0.0, suppressed));
  EXPECT_TRUE(filter.should_emit("b", 0.1, suppressed));
  EXPECT_FALSE(filter.should_emit("a", 0.2, suppressed));
  EXPECT_FALSE(filter.should_emit("b", 0.3, suppressed));
}

TEST(ScriptErrorFilterTest, tracking_is_bounded)
{
  ScriptErrorFilter filter;
  int suppressed = 0;
  for (size_t i = 0; i < ScriptErrorFilter::MAX_TRACKED * 3; ++i)
    EXPECT_TRUE(filter.should_emit("msg" + std::to_string(i), static_cast<double>(i) * 0.001, suppressed));
}
