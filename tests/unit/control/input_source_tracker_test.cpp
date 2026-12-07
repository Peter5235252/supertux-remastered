//  SuperTux
//  Copyright (C) 2026 SuperTux Development Team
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

#include "control/input_source_tracker.hpp"

namespace {
constexpr int kDead = 8000;
using S = InputSourceTracker;
}

TEST(InputSourceTrackerTest, SetAndReleaseSingleSource)
{
  InputSourceTracker t;
  EXPECT_FALSE(t.held(Control::LEFT));
  EXPECT_TRUE(t.set(Control::LEFT, S::SOURCE_BUTTON, true));
  EXPECT_TRUE(t.held(Control::LEFT));
  EXPECT_FALSE(t.set(Control::LEFT, S::SOURCE_BUTTON, false));
  EXPECT_FALSE(t.held(Control::LEFT));
}

TEST(InputSourceTrackerTest, AxisInDeadzoneKeepsHeldDpad)
{
  InputSourceTracker t;
  t.set(Control::LEFT, S::SOURCE_BUTTON, true);   // D-pad left held
  t.set_axis(Control::LEFT, Control::RIGHT, 100, kDead);  // stick jitters in deadzone
  EXPECT_TRUE(t.held(Control::LEFT));
  EXPECT_FALSE(t.held(Control::RIGHT));
}

TEST(InputSourceTrackerTest, DpadReleaseKeepsHeldAxis)
{
  InputSourceTracker t;
  t.set_axis(Control::LEFT, Control::RIGHT, -20000, kDead);
  t.set(Control::LEFT, S::SOURCE_BUTTON, true);
  t.set(Control::LEFT, S::SOURCE_BUTTON, false);
  EXPECT_TRUE(t.held(Control::LEFT));
  t.set_axis(Control::LEFT, Control::RIGHT, 0, kDead);
  EXPECT_FALSE(t.held(Control::LEFT));
}

TEST(InputSourceTrackerTest, AxisDirectionsAreExclusive)
{
  InputSourceTracker t;
  t.set_axis(Control::LEFT, Control::RIGHT, -20000, kDead);
  EXPECT_TRUE(t.held(Control::LEFT));
  EXPECT_FALSE(t.held(Control::RIGHT));
  t.set_axis(Control::LEFT, Control::RIGHT, 20000, kDead);
  EXPECT_FALSE(t.held(Control::LEFT));
  EXPECT_TRUE(t.held(Control::RIGHT));
}

TEST(InputSourceTrackerTest, DeadzoneBoundaryIsExclusive)
{
  InputSourceTracker t;
  t.set_axis(Control::UP, Control::DOWN, kDead, kDead);
  EXPECT_FALSE(t.held(Control::DOWN));
  t.set_axis(Control::UP, Control::DOWN, kDead + 1, kDead);
  EXPECT_TRUE(t.held(Control::DOWN));
  t.set_axis(Control::UP, Control::DOWN, -kDead, kDead);
  EXPECT_FALSE(t.held(Control::UP));
  EXPECT_FALSE(t.held(Control::DOWN));
}

TEST(InputSourceTrackerTest, DpadOppositeDirectionUnaffectedByAxis)
{
  InputSourceTracker t;
  t.set(Control::RIGHT, S::SOURCE_BUTTON, true);
  t.set_axis(Control::LEFT, Control::RIGHT, -20000, kDead);
  EXPECT_TRUE(t.held(Control::LEFT));
  EXPECT_TRUE(t.held(Control::RIGHT));  // button still holds it
}

TEST(InputSourceTrackerTest, ThreeSourcesNeedAllReleased)
{
  InputSourceTracker t;
  t.set(Control::UP, S::SOURCE_AXIS, true);
  t.set(Control::UP, S::SOURCE_HAT, true);
  t.set(Control::UP, S::SOURCE_BUTTON, true);
  t.set(Control::UP, S::SOURCE_AXIS, false);
  t.set(Control::UP, S::SOURCE_HAT, false);
  EXPECT_TRUE(t.held(Control::UP));
  t.set(Control::UP, S::SOURCE_BUTTON, false);
  EXPECT_FALSE(t.held(Control::UP));
}

TEST(InputSourceTrackerTest, RepeatedSetIsIdempotent)
{
  InputSourceTracker t;
  t.set(Control::JUMP, S::SOURCE_BUTTON, true);
  t.set(Control::JUMP, S::SOURCE_BUTTON, true);
  t.set(Control::JUMP, S::SOURCE_BUTTON, false);
  EXPECT_FALSE(t.held(Control::JUMP));
}

TEST(InputSourceTrackerTest, ResetClearsEverything)
{
  InputSourceTracker t;
  t.set(Control::LEFT, S::SOURCE_BUTTON, true);
  t.set_axis(Control::UP, Control::DOWN, 30000, kDead);
  t.reset();
  EXPECT_FALSE(t.held(Control::LEFT));
  EXPECT_FALSE(t.held(Control::DOWN));
}
