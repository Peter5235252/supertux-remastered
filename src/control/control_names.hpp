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
#pragma once

#include <SDL3/SDL.h>
#include <string>

#include "control/controller.hpp"

/** Translated, human-readable name of a control, e.g. "Jump" or "Pause". */
std::string get_control_display_name(Control control);

/** Translated name of a keyboard key, e.g. "Left Shift" or "Space". */
std::string get_key_display_name(SDL_Scancode key);

/** Name of a gamepad button as printed on the controller, e.g. "A", "LB",
    "Start" or "D-pad Up". Falls back to SDL's own name for unknown buttons. */
std::string get_gamepad_button_name(SDL_GamepadButton button);

/** Name for a raw joystick button. When a connected device is a known gamepad,
    the button is shown with its gamepad name (e.g. "Button 0 (A)"); otherwise
    just "Button N". A negative number means unbound. */
std::string get_joystick_button_name(int button);

/** Name for a joystick axis value as stored in JoystickConfig (axis number + 1,
    negative for the negative direction), e.g. "Axis -X". */
std::string get_joystick_axis_name(int axis);

/** Name for an SDL_HAT_* direction, e.g. "Hat Up". */
std::string get_joystick_hat_name(int hat_dir);
