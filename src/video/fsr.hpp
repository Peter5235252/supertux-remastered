//  SuperTux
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

#pragma once

#include <algorithm>

#include "math/rect.hpp"
#include "math/size.hpp"
#include "video/layer.hpp"

/** Pure logic shared by the renderers for the world-only FSR upscale: which
    config modes do what, how a request is assigned to the world or the UI
    phase, and the render-scale / viewport math. No GPU or SDL calls, so it is
    unit tested (tests/unit/fsr_test.cpp).

    A frame has two phases. The WORLD phase is drawn at the reduced FSR
    resolution and upscaled; the UI phase is drawn afterwards at native
    resolution on top of the upscaled world. */
namespace fsr {

// Values of Config::fsr_mode.
constexpr int MODE_OFF = 0;
constexpr int MODE_ULTRA_QUALITY = 1;
constexpr int MODE_QUALITY = 2;
constexpr int MODE_BALANCED = 3;
constexpr int MODE_PERFORMANCE = 4;
constexpr int MODE_SHARPEN_ONLY = 5;

/** EASU upscale runs (internal resolution below native). */
inline bool upscales(int mode)
{
  return mode >= MODE_ULTRA_QUALITY && mode <= MODE_PERFORMANCE;
}

/** FSR applies to the world only and the UI is drawn after it: every mode
    that runs EASU and/or RCAS. Off and out-of-range values are one phase. */
inline bool splits_ui(int mode)
{
  return mode >= MODE_ULTRA_QUALITY && mode <= MODE_SHARPEN_ONLY;
}

/** Internal render scale per axis (1.0 when not upscaling). */
inline float render_scale(int mode)
{
  switch (mode)
  {
    case MODE_ULTRA_QUALITY: return 0.77f;
    case MODE_QUALITY: return 0.67f;
    case MODE_BALANCED: return 0.59f;
    case MODE_PERFORMANCE: return 0.50f;
    default: return 1.0f; // off, sharpen only (full resolution), unknown
  }
}

/** Internal target size for a native size; never zero. */
inline Size scaled_size(int native_w, int native_h, float scale)
{
  return Size(std::max(1, static_cast<int>(static_cast<float>(native_w) * scale)),
              std::max(1, static_cast<int>(static_cast<float>(native_h) * scale)));
}

/** Map a native-pixel viewport rectangle into a target that is k times
    as large (k = target width / native width), truncating like the renderer
    always did. */
inline Rect scale_rect(const Rect& r, float k)
{
  return Rect(static_cast<int>(static_cast<float>(r.left) * k),
              static_cast<int>(static_cast<float>(r.top) * k),
              static_cast<int>(static_cast<float>(r.right) * k),
              static_cast<int>(static_cast<float>(r.bottom) * k));
}

enum class Phase { WORLD, UI };

/** Phase of a drawing request. UI is everything at LAYER_HUD or above
    (HUD, menus, console, dialogs, captions, editor widgets, fades at
    LAYER_GUI+) plus requests an owner explicitly marked as UI
    (DrawingContext::UIScope) because they are text or widgets that live at
    a world layer (level intro card, editor hints, world map messages).
    Everything else is world. The context being an overlay does not decide
    it: the only overlay request below LAYER_HUD is the shrink fade, which is
    deliberately layered under the HUD and stays in the world phase. */
inline Phase classify(bool marked_ui, int layer)
{
  return (marked_ui || layer >= LAYER_HUD) ? Phase::UI : Phase::WORLD;
}

} // namespace fsr
