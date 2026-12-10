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

#include <optional>
#include <string>

#include "math/rectf.hpp"
#include "math/vector.hpp"
#include "video/surface_ptr.hpp"

class Canvas;
class Sprite;

/** The Santa hat on Tux's head.
 *
 *  The Tux art has no layers, so the hat is a second picture drawn over Tux, and each frame
 *  of Tux has an entry that says where the head is (and how far it is tilted):
 *  `tux_hat_anchors.inc`, made from the pictures by `tools/tux_hat_anchors.py`. The hat follows
 *  Tux's animation because the entry is looked up by the picture of the frame being drawn. A
 *  frame with no usable head (tumbling in a backflip, growing up) hides the hat. The hat also
 *  follows the sprite's rotation (swimming) and a left-facing Tux (the entry is mirrored).
 *
 *  The hat pictures are the existing Santa hat art (`images/creatures/tux/santahat/`), cropped. */
class TuxHat final
{
public:
  /** Where and how the hat is drawn on one frame. */
  struct Placement
  {
    SurfacePtr surface;
    Vector pos;      //< top left of the hat picture, unrotated
    Vector size;     //< size of the hat picture as drawn
    float angle = 0; //< degrees, clockwise (what `Canvas::draw_surface` takes)
  };

  TuxHat();
  ~TuxHat();

  /** The placement for `tux` as drawn with `Sprite::draw(canvas, pos, ...)`. `scale` is 1 for
   *  normal drawing; for a picture of Tux drawn bigger (the Wardrobe) pass the factor and the
   *  position the sprite would be drawn at. `tilted` false leaves out the head tilt and the
   *  sprite's rotation (the scaled drawing cannot turn a picture). nullopt when the hat is
   *  hidden for this frame. */
  std::optional<Placement> place(const Sprite& tux, const Vector& pos, float scale = 1.0f, bool tilted = true) const;

  /** Draws the hat on a Tux that was just drawn at `pos` (same `pos` as the sprite's draw). */
  void draw(Canvas& canvas, const Sprite& tux, const Vector& pos, int layer) const;

  /** Draws the hat on a Tux drawn with `Sprite::draw_scaled` into `frame_rect` (the whole frame
   *  picture, not just the hitbox). The tilt of the head is left out. */
  void draw_scaled(Canvas& canvas, const Sprite& tux, const Rectf& frame_rect, int layer) const;

  /** What the table says about a frame picture ("images/creatures/tux/big/walk-3.png", or just
   *  "big/walk-3.png"): -1 not listed, 0 hat hidden, 1 side hat, 2 back hat. For tests. */
  static int anchor_mode(const std::string& frame_file);
  /** Where the head is in a frame (x, y in the picture, angle in degrees); for tests. */
  static std::optional<Vector> anchor_position(const std::string& frame_file);

private:
  SurfacePtr m_side;
  SurfacePtr m_side_left;
  SurfacePtr m_back;
  SurfacePtr m_back_left;

private:
  TuxHat(const TuxHat&) = delete;
  TuxHat& operator=(const TuxHat&) = delete;
};
