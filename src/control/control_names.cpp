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
#include "control/control_names.hpp"

#include <cstdlib>
#include <fmt/format.h>
#include <sstream>

#include "util/gettext.hpp"

std::string
get_control_display_name(Control control)
{
  switch (control)
  {
    case Control::UP: return _("Up");
    case Control::DOWN: return _("Down");
    case Control::LEFT: return _("Left");
    case Control::RIGHT: return _("Right");
    case Control::JUMP: return _("Jump");
    case Control::ACTION: return _("Action");
    case Control::ITEM: return _("Item Pocket");
    case Control::START: return _("Pause");
    case Control::ESCAPE: return _("Escape");
    case Control::MENU_SELECT: return _("Menu Select");
    case Control::MENU_SELECT_SPACE: return _("Menu Select");
    case Control::MENU_BACK: return _("Menu Back");
    case Control::REMOVE: return _("Remove");
    case Control::CHEAT_MENU: return _("Cheat Menu");
    case Control::DEBUG_MENU: return _("Debug Menu");
    case Control::CONSOLE: return _("Console");
    case Control::PEEK_LEFT: return _("Peek Left");
    case Control::PEEK_RIGHT: return _("Peek Right");
    case Control::PEEK_UP: return _("Peek Up");
    case Control::PEEK_DOWN: return _("Peek Down");
    default: return Control_to_string(control);
  }
}

std::string
get_key_display_name(SDL_Scancode key)
{
  switch (key) {
    case SDL_SCANCODE_UNKNOWN:
      return _("None");
    case SDL_SCANCODE_UP:
      return _("Up cursor");
    case SDL_SCANCODE_DOWN:
      return _("Down cursor");
    case SDL_SCANCODE_LEFT:
      return _("Left cursor");
    case SDL_SCANCODE_RIGHT:
      return _("Right cursor");
    case SDL_SCANCODE_RETURN:
      return _("Return");
    case SDL_SCANCODE_SPACE:
      return _("Space");
    case SDL_SCANCODE_RSHIFT:
      return _("Right Shift");
    case SDL_SCANCODE_LSHIFT:
      return _("Left Shift");
    case SDL_SCANCODE_RCTRL:
      return _("Right Control");
    case SDL_SCANCODE_LCTRL:
      return _("Left Control");
    case SDL_SCANCODE_RALT:
      return _("Right Alt");
    case SDL_SCANCODE_LALT:
      return _("Left Alt");
    case SDL_SCANCODE_RGUI:
      return _("Right Command");
    case SDL_SCANCODE_LGUI:
      return _("Left Command");
    default:
      return SDL_GetScancodeName(key);
  }
}

std::string
get_gamepad_button_name(SDL_GamepadButton button)
{
  switch (button)
  {
    case SDL_GAMEPAD_BUTTON_SOUTH: return "A";
    case SDL_GAMEPAD_BUTTON_EAST: return "B";
    case SDL_GAMEPAD_BUTTON_WEST: return "X";
    case SDL_GAMEPAD_BUTTON_NORTH: return "Y";
    case SDL_GAMEPAD_BUTTON_BACK: return _("Back");
    case SDL_GAMEPAD_BUTTON_GUIDE: return _("Guide");
    case SDL_GAMEPAD_BUTTON_START: return _("Start");
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return _("Left Stick");
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return _("Right Stick");
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "LB";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "RB";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return _("D-pad Up");
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return _("D-pad Down");
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return _("D-pad Left");
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return _("D-pad Right");
    default:
    {
      const char* name = SDL_GetGamepadStringForButton(button);
      return name ? name : _("Unknown");
    }
  }
}

namespace {

/** Looks for a connected gamepad that maps the given raw joystick button to a
    gamepad button. Returns SDL_GAMEPAD_BUTTON_INVALID if none does. */
SDL_GamepadButton
find_gamepad_button(int joy_button)
{
  SDL_GamepadButton result = SDL_GAMEPAD_BUTTON_INVALID;

  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  if (!ids)
    return result;

  for (int i = 0; i < count && result == SDL_GAMEPAD_BUTTON_INVALID; ++i)
  {
    SDL_Gamepad* gamepad = SDL_GetGamepadFromID(ids[i]);
    const bool opened_here = (gamepad == nullptr);
    if (opened_here)
      gamepad = SDL_OpenGamepad(ids[i]);
    if (!gamepad)
      continue;

    int bind_count = 0;
    SDL_GamepadBinding** bindings = SDL_GetGamepadBindings(gamepad, &bind_count);
    if (bindings)
    {
      for (int b = 0; b < bind_count; ++b)
      {
        if (bindings[b]->input_type == SDL_GAMEPAD_BINDTYPE_BUTTON &&
            bindings[b]->input.button == joy_button &&
            bindings[b]->output_type == SDL_GAMEPAD_BINDTYPE_BUTTON)
        {
          result = bindings[b]->output.button;
          break;
        }
      }
      SDL_free(bindings);
    }

    if (opened_here)
      SDL_CloseGamepad(gamepad);
  }

  SDL_free(ids);
  return result;
}

} // namespace

std::string
get_joystick_button_name(int button)
{
  if (button < 0)
    return _("None");

  const SDL_GamepadButton gamepad_button = find_gamepad_button(button);
  if (gamepad_button != SDL_GAMEPAD_BUTTON_INVALID)
    return fmt::format(fmt::runtime(_("Button {} ({})")), button,
                       get_gamepad_button_name(gamepad_button));

  return fmt::format(fmt::runtime(_("Button {}")), button);
}

std::string
get_joystick_axis_name(int axis)
{
  if (axis == 0)
    return _("None");

  // The sign and axis letters are symbols, not words, so they are not translated.
  std::string label = (axis < 0) ? "-" : "+";
  switch (std::abs(axis))
  {
    case 1: label += "X"; break;
    case 2: label += "Y"; break;
    case 3: label += "X2"; break;
    case 4: label += "Y2"; break;
    default: label += std::to_string(std::abs(axis)); break;
  }
  return fmt::format(fmt::runtime(_("Axis {}")), label);
}

std::string
get_joystick_hat_name(int hat_dir)
{
  switch (hat_dir)
  {
    case SDL_HAT_UP: return _("Hat Up");
    case SDL_HAT_DOWN: return _("Hat Down");
    case SDL_HAT_LEFT: return _("Hat Left");
    case SDL_HAT_RIGHT: return _("Hat Right");
    default: return _("Unknown");
  }
}
