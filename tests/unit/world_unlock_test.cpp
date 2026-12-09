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

// The rule that decides whether a bonus world (e.g. the Retro Vault) is open in
// the contrib menu: enough Tux Dolls, and, when the world's info file names a
// story level ("unlock-worldmap" / "unlock-level"), that level solved too.

#include <gtest/gtest.h>

#include "supertux/world.hpp"

TEST(WorldUnlockTest, world_without_requirements_is_open)
{
  EXPECT_TRUE(World::is_unlocked(0, 0, false, false));
}

TEST(WorldUnlockTest, tux_doll_count_gates_a_world)
{
  EXPECT_FALSE(World::is_unlocked(39, 40, false, false));
  EXPECT_TRUE(World::is_unlocked(40, 40, false, false));
  EXPECT_TRUE(World::is_unlocked(41, 40, false, false));
}

TEST(WorldUnlockTest, story_level_gates_a_world)
{
  EXPECT_FALSE(World::is_unlocked(0, 0, true, false));
  EXPECT_TRUE(World::is_unlocked(0, 0, true, true));
}

TEST(WorldUnlockTest, a_world_can_need_both)
{
  EXPECT_FALSE(World::is_unlocked(5, 10, true, true));   // level solved, too few dolls
  EXPECT_FALSE(World::is_unlocked(10, 10, true, false)); // enough dolls, level unsolved
  EXPECT_TRUE(World::is_unlocked(10, 10, true, true));
}

TEST(WorldUnlockTest, solved_flag_is_ignored_without_a_story_requirement)
{
  EXPECT_TRUE(World::is_unlocked(0, 0, false, false));
  EXPECT_TRUE(World::is_unlocked(0, 0, false, true));
}
