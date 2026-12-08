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

#include "editor/object_clipboard.hpp"
#include "supertux/game_object.hpp"
#include "supertux/game_object_factory.hpp"
#include "supertux/moving_object.hpp"

namespace {

// A simple, sprite-less moving object that can be built without a video system.
std::unique_ptr<GameObject> make_wind(float x, float y)
{
  return GameObjectFactory::instance().create("wind", Vector(x, y));
}

} // namespace

TEST(ObjectClipboard, round_trip_keeps_class_and_position)
{
  auto original = make_wind(96.0f, 160.0f);
  ASSERT_TRUE(original);
  auto* moving = dynamic_cast<MovingObject*>(original.get());
  ASSERT_TRUE(moving);

  const std::string text = ObjectClipboard::serialize({original.get()});
  ASSERT_FALSE(text.empty());
  EXPECT_TRUE(ObjectClipboard::is_clipboard_text(text));
  EXPECT_EQ(text.find("(supertux-objects"), 0u);

  auto pasted = ObjectClipboard::deserialize(text);
  ASSERT_EQ(1u, pasted.size());
  ASSERT_TRUE(pasted[0].object);
  EXPECT_EQ(original->get_class_name(), pasted[0].object->get_class_name());
  EXPECT_FALSE(pasted[0].path);

  auto* copy = dynamic_cast<MovingObject*>(pasted[0].object.get());
  ASSERT_TRUE(copy);
  EXPECT_FLOAT_EQ(moving->get_bbox().get_left(), copy->get_bbox().get_left());
  EXPECT_FLOAT_EQ(moving->get_bbox().get_top(), copy->get_bbox().get_top());
  EXPECT_FLOAT_EQ(moving->get_bbox().get_width(), copy->get_bbox().get_width());
  EXPECT_FLOAT_EQ(moving->get_bbox().get_height(), copy->get_bbox().get_height());
  // The text is stable: copying the copy yields the same object text.
  EXPECT_EQ(text, ObjectClipboard::serialize({copy}));
}

TEST(ObjectClipboard, several_objects_round_trip)
{
  auto a = make_wind(0.0f, 0.0f);
  auto b = make_wind(64.0f, 32.0f);
  auto pasted = ObjectClipboard::deserialize(ObjectClipboard::serialize({a.get(), b.get()}));
  ASSERT_EQ(2u, pasted.size());
  auto* second = dynamic_cast<MovingObject*>(pasted[1].object.get());
  ASSERT_TRUE(second);
  EXPECT_FLOAT_EQ(64.0f, second->get_bbox().get_left());
  EXPECT_FLOAT_EQ(32.0f, second->get_bbox().get_top());
}

TEST(ObjectClipboard, nothing_to_copy_gives_empty_text)
{
  EXPECT_TRUE(ObjectClipboard::serialize({}).empty());
  EXPECT_TRUE(ObjectClipboard::serialize({nullptr}).empty());
}

TEST(ObjectClipboard, foreign_or_broken_text_is_ignored)
{
  EXPECT_FALSE(ObjectClipboard::is_clipboard_text(""));
  EXPECT_FALSE(ObjectClipboard::is_clipboard_text("hello world"));
  EXPECT_TRUE(ObjectClipboard::deserialize("hello world").empty());
  EXPECT_TRUE(ObjectClipboard::deserialize("(supertux-objects (no-such-object-class (x 1)))").empty());
  EXPECT_TRUE(ObjectClipboard::deserialize("(supertux-objects (wind (x 1)").empty());
  EXPECT_TRUE(ObjectClipboard::deserialize("(supertux-level (wind (x 1)))").empty());
}

TEST(ObjectClipboard, paste_offset_centers_on_target)
{
  const Rectf bounds(10.0f, 20.0f, 30.0f, 60.0f); // 20 x 40
  const Vector offset = ObjectClipboard::paste_offset(bounds, Vector(100.0f, 200.0f), 0.0f);
  // New top-left must be (90, 180).
  EXPECT_FLOAT_EQ(80.0f, offset.x);
  EXPECT_FLOAT_EQ(160.0f, offset.y);
}

TEST(ObjectClipboard, paste_offset_snaps_top_left_to_grid)
{
  const Rectf bounds(10.0f, 20.0f, 30.0f, 60.0f);
  const Vector offset = ObjectClipboard::paste_offset(bounds, Vector(100.0f, 200.0f), 32.0f);
  // Grid cell containing (100, 200) starts at (96, 192).
  EXPECT_FLOAT_EQ(86.0f, offset.x);
  EXPECT_FLOAT_EQ(172.0f, offset.y);
}
