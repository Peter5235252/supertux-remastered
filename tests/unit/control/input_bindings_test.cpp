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

#include <sstream>

#include "control/control_names.hpp"
#include "control/joystick_config.hpp"
#include "control/keyboard_config.hpp"
#include "util/reader_document.hpp"
#include "util/reader_mapping.hpp"
#include "util/writer.hpp"

namespace {

std::string write_keyboard(KeyboardConfig& config)
{
  std::ostringstream out;
  {
    Writer writer(out);
    writer.start_list("keymap");
    config.write(writer);
    writer.end_list("keymap");
  }
  return out.str();
}

void read_keyboard(KeyboardConfig& config, const std::string& text)
{
  std::istringstream in(text);
  auto doc = ReaderDocument::from_stream(in);
  config.read(doc.get_root().get_mapping());
}

} // namespace

TEST(KeyboardConfigTest, pause_is_bound_by_default)
{
  KeyboardConfig config;
  EXPECT_EQ(config.reversemap_key(0, Control::START), SDL_SCANCODE_P);
}

TEST(KeyboardConfigTest, find_conflict)
{
  KeyboardConfig config;

  // Space is Jump by default.
  auto conflict = config.find_conflict(SDL_SCANCODE_SPACE, 0, Control::ACTION);
  ASSERT_TRUE(conflict.has_value());
  EXPECT_EQ(conflict->control, Control::JUMP);
  EXPECT_EQ(conflict->player, 0);

  // Same binding is not a conflict, neither is a free key.
  EXPECT_FALSE(config.find_conflict(SDL_SCANCODE_SPACE, 0, Control::JUMP).has_value());
  EXPECT_FALSE(config.find_conflict(SDL_SCANCODE_Q, 0, Control::JUMP).has_value());

  // The same key for another player still conflicts.
  EXPECT_TRUE(config.find_conflict(SDL_SCANCODE_SPACE, 1, Control::JUMP).has_value());
}

TEST(KeyboardConfigTest, reset_to_defaults)
{
  KeyboardConfig config;
  config.bind_key(SDL_SCANCODE_Q, 0, Control::START);
  config.bind_key(SDL_SCANCODE_X, 0, Control::JUMP);
  config.bind_key(SDL_SCANCODE_Y, 1, Control::JUMP);

  config.reset_to_defaults(0);
  EXPECT_EQ(config.reversemap_key(0, Control::JUMP), SDL_SCANCODE_SPACE);
  EXPECT_EQ(config.reversemap_key(0, Control::START), SDL_SCANCODE_P);
  EXPECT_EQ(config.reversemap_key(1, Control::JUMP), SDL_SCANCODE_Y);

  config.reset_to_defaults(1);
  EXPECT_EQ(config.reversemap_key(1, Control::JUMP), SDL_SCANCODE_UNKNOWN);
}

TEST(KeyboardConfigTest, rebound_pause_survives_save_and_load)
{
  KeyboardConfig config;
  config.bind_key(SDL_SCANCODE_O, 0, Control::START);
  config.bind_key(SDL_SCANCODE_X, 0, Control::JUMP);

  KeyboardConfig loaded;
  read_keyboard(loaded, write_keyboard(config));

  EXPECT_EQ(loaded.reversemap_key(0, Control::START), SDL_SCANCODE_O);
  EXPECT_EQ(loaded.reversemap_key(0, Control::JUMP), SDL_SCANCODE_X);
  // The old default keys must not come back.
  EXPECT_FALSE(loaded.find_conflict(SDL_SCANCODE_P, 0, Control::START).has_value());
  EXPECT_FALSE(loaded.find_conflict(SDL_SCANCODE_SPACE, 0, Control::JUMP).has_value());
}

TEST(KeyboardConfigTest, unbound_control_stays_unbound_after_reload)
{
  KeyboardConfig config;
  config.bind_key(SDL_SCANCODE_X, 0, Control::JUMP);
  // Replacing Left Ctrl for Jump removes it from Action; Action has no key left.
  config.bind_key(SDL_SCANCODE_LCTRL, 0, Control::JUMP);
  ASSERT_EQ(config.reversemap_key(0, Control::ACTION), SDL_SCANCODE_UNKNOWN);

  KeyboardConfig loaded;
  read_keyboard(loaded, write_keyboard(config));
  EXPECT_EQ(loaded.reversemap_key(0, Control::ACTION), SDL_SCANCODE_UNKNOWN);
  EXPECT_EQ(loaded.reversemap_key(0, Control::JUMP), SDL_SCANCODE_LCTRL);
}

TEST(KeyboardConfigTest, default_config_round_trips_with_secondary_keys)
{
  KeyboardConfig config;
  KeyboardConfig loaded;
  read_keyboard(loaded, write_keyboard(config));

  // Arrow keys and WASD both stay bound to the same control.
  EXPECT_FALSE(loaded.find_conflict(SDL_SCANCODE_W, 0, Control::UP).has_value());
  EXPECT_FALSE(loaded.find_conflict(SDL_SCANCODE_UP, 0, Control::UP).has_value());
  EXPECT_FALSE(loaded.find_conflict(SDL_SCANCODE_P, 0, Control::START).has_value());
  EXPECT_FALSE(loaded.find_conflict(SDL_SCANCODE_PAUSE, 0, Control::START).has_value());
}

TEST(KeyboardConfigTest, old_config_without_pause_entries_loads)
{
  // Version 1 file as written before Pause became configurable, with only a few keys.
  KeyboardConfig loaded;
  read_keyboard(loaded,
                "(keymap (version 1) (jump-with-up #f)"
                " (map (key 27) (control \"jump\"))"
                " (map (key 80) (control \"left\")))");
  EXPECT_EQ(loaded.reversemap_key(0, Control::JUMP), SDL_SCANCODE_X);
  EXPECT_EQ(loaded.reversemap_key(0, Control::LEFT), SDL_SCANCODE_LEFT);
  EXPECT_EQ(loaded.reversemap_key(0, Control::START), SDL_SCANCODE_P);
  EXPECT_EQ(loaded.reversemap_key(0, Control::ACTION), SDL_SCANCODE_LCTRL);
}

TEST(KeyboardConfigTest, version_zero_config_is_ignored)
{
  KeyboardConfig loaded;
  read_keyboard(loaded, "(keymap (map (key 27) (control \"jump\")))");
  EXPECT_EQ(loaded.reversemap_key(0, Control::JUMP), SDL_SCANCODE_SPACE);
}

TEST(JoystickConfigTest, conflict_and_reset)
{
  JoystickConfig config;

  auto conflict = config.find_button_conflict(0, 1, Control::JUMP);
  ASSERT_TRUE(conflict.has_value());
  EXPECT_EQ(*conflict, Control::ACTION);
  EXPECT_FALSE(config.find_button_conflict(0, 1, Control::ACTION).has_value());
  EXPECT_FALSE(config.find_button_conflict(0, 9, Control::JUMP).has_value());

  config.bind_joybutton(0, 9, Control::ACTION);
  EXPECT_EQ(config.reversemap_joybutton(Control::ACTION), 9);

  config.reset_to_defaults();
  EXPECT_EQ(config.reversemap_joybutton(Control::ACTION), 1);
  EXPECT_EQ(config.reversemap_joyaxis(Control::LEFT), -1);
}

TEST(ControlNamesTest, gamepad_buttons_have_familiar_names)
{
  EXPECT_EQ(get_gamepad_button_name(SDL_GAMEPAD_BUTTON_SOUTH), "A");
  EXPECT_EQ(get_gamepad_button_name(SDL_GAMEPAD_BUTTON_EAST), "B");
  EXPECT_EQ(get_gamepad_button_name(SDL_GAMEPAD_BUTTON_WEST), "X");
  EXPECT_EQ(get_gamepad_button_name(SDL_GAMEPAD_BUTTON_NORTH), "Y");
  EXPECT_EQ(get_gamepad_button_name(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), "LB");
  EXPECT_EQ(get_gamepad_button_name(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER), "RB");
  EXPECT_EQ(get_gamepad_button_name(SDL_GAMEPAD_BUTTON_START), "Start");
  EXPECT_EQ(get_gamepad_button_name(SDL_GAMEPAD_BUTTON_BACK), "Back");
  EXPECT_EQ(get_gamepad_button_name(SDL_GAMEPAD_BUTTON_DPAD_UP), "D-pad Up");
}

TEST(ControlNamesTest, joystick_input_names)
{
  EXPECT_EQ(get_joystick_button_name(-1), "None");
  EXPECT_EQ(get_joystick_axis_name(-1), "Axis -X");
  EXPECT_EQ(get_joystick_axis_name(2), "Axis +Y");
  EXPECT_EQ(get_joystick_hat_name(SDL_HAT_LEFT), "Hat Left");
  EXPECT_EQ(get_control_display_name(Control::START), "Pause");
}
