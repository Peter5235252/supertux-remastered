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

#ifndef HEADER_SUPERTUX_CONTROL_INPUT_SOURCE_TRACKER_HPP
#define HEADER_SUPERTUX_CONTROL_INPUT_SOURCE_TRACKER_HPP

#include <array>
#include <cstdint>

#include "control/controller.hpp"

/**
 * Remembers which kind of physical input (analog axis, button/D-pad, hat)
 * currently holds each Control, so that several sources mapped to the same
 * Control do not release each other. A Control is held while any source holds it.
 */
class InputSourceTracker final
{
public:
  enum Source : uint8_t
  {
    SOURCE_AXIS = 1 << 0,
    SOURCE_BUTTON = 1 << 1,
    SOURCE_HAT = 1 << 2,
    // Secondary effect of a source, e.g. "jump with up": must not be
    // released by the button that normally owns the Control.
    SOURCE_MIRROR = 1 << 3
  };

  InputSourceTracker() : m_held() {}

  /** Sets or clears one source's claim on a control.
   *  @returns whether the control is held afterwards by any source. */
  bool set(Control control, Source source, bool value)
  {
    uint8_t& mask = m_held[static_cast<size_t>(control)];
    if (value)
      mask = static_cast<uint8_t>(mask | source);
    else
      mask = static_cast<uint8_t>(mask & ~source);
    return mask != 0;
  }

  /** Feeds an analog axis position as a pair of opposite controls from SOURCE_AXIS.
   *  Inside the dead zone only the axis' own claim is released, so a D-pad
   *  direction held at the same time stays held. */
  void set_axis(Control negative, Control positive, int value, int dead_zone)
  {
    set(negative, SOURCE_AXIS, value < -dead_zone);
    set(positive, SOURCE_AXIS, value > dead_zone);
  }

  bool held(Control control) const { return m_held[static_cast<size_t>(control)] != 0; }

  void reset() { m_held.fill(0); }

private:
  std::array<uint8_t, static_cast<size_t>(Control::CONTROLCOUNT)> m_held;
};

#endif

/* EOF */
