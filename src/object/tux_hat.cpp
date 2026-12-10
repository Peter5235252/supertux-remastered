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

#include "object/tux_hat.hpp"

#include <cmath>
#include <unordered_map>

#include "math/util.hpp"
#include "sprite/sprite.hpp"
#include "video/blend.hpp"
#include "video/canvas.hpp"
#include "video/color.hpp"
#include "video/flip.hpp"
#include "video/surface.hpp"

namespace {

enum Mode { HIDDEN = 0, SIDE = 1, BACK = 2 };

struct Anchor
{
  float x, y, angle;
  int mode;
};

const std::unordered_map<std::string, Anchor>& anchors()
{
  struct Entry { const char* frame; float x, y, angle; int mode; };
  static const Entry table[] = {
#include "object/tux_hat_anchors.inc"
  };
  static const std::unordered_map<std::string, Anchor> map = [] {
    std::unordered_map<std::string, Anchor> m;
    for (const Entry& e : table)
      m[e.frame] = Anchor{e.x, e.y, e.angle, e.mode};
    return m;
  }();
  return map;
}

// The hat pictures: crops of the old Santa hat set, and the point of each that sits on the head
// (the eye for the side hat, the top of the head for the back hat). Keep in step with
// tools/tux_hat_anchors.py.
const char* const SIDE_FILE = "images/creatures/tux/santahat/big/stand.png";
const Rect SIDE_RECT(10, 3, 45, 28);
const Vector SIDE_ATTACH(21.6f, 19.5f);
const char* const BACK_FILE = "images/creatures/tux/santahat/big/climb-0.png";
const Rect BACK_RECT(11, 9, 39, 44);
const Vector BACK_ATTACH(14.0f, 28.0f);

/** "images/creatures/tux/big/walk-3.png#recolor=..." -> "big/walk-3.png" */
std::string frame_key(const std::string& file)
{
  static const std::string prefix = "images/creatures/tux/";
  std::string key = file.substr(0, file.find('#'));
  if (key.compare(0, prefix.size(), prefix) == 0)
    key.erase(0, prefix.size());
  return key;
}

Vector rotated(const Vector& v, float degrees)
{
  const float r = math::radians(degrees);
  return Vector(v.x * std::cos(r) - v.y * std::sin(r), v.x * std::sin(r) + v.y * std::cos(r));
}

} // namespace

TuxHat::TuxHat() :
  m_side(Surface::from_file(SIDE_FILE, SIDE_RECT)),
  m_side_left(m_side->clone(HORIZONTAL_FLIP)),
  m_back(Surface::from_file(BACK_FILE, BACK_RECT)),
  m_back_left(m_back->clone(HORIZONTAL_FLIP))
{
}

TuxHat::~TuxHat()
{
}

int
TuxHat::anchor_mode(const std::string& frame_file)
{
  const auto it = anchors().find(frame_key(frame_file));
  return it == anchors().end() ? -1 : it->second.mode;
}

std::optional<Vector>
TuxHat::anchor_position(const std::string& frame_file)
{
  const auto it = anchors().find(frame_key(frame_file));
  if (it == anchors().end() || it->second.mode == HIDDEN)
    return std::nullopt;
  return Vector(it->second.x, it->second.y);
}

std::optional<TuxHat::Placement>
TuxHat::place(const Sprite& tux, const Vector& pos, float scale, bool tilted) const
{
  const SurfacePtr frame = tux.get_current_action_surface();
  if (!frame)
    return std::nullopt;
  const auto it = anchors().find(frame_key(frame->get_filename()));
  if (it == anchors().end() || it->second.mode == HIDDEN)
    return std::nullopt;
  const Anchor& anchor = it->second;

  const bool left = (frame->get_flip() & HORIZONTAL_FLIP) != 0;
  const float frame_w = static_cast<float>(frame->get_width());
  const float frame_h = static_cast<float>(frame->get_height());

  // Mirrored actions (Tux facing left) draw the same frame flipped: mirror the anchor with it.
  Vector a(left ? frame_w - anchor.x : anchor.x, anchor.y);
  float angle = tilted ? (left ? -anchor.angle : anchor.angle) : 0.0f;

  // The sprite is drawn with its top left at pos minus the hitbox offset.
  const Vector top_left = pos - Vector(tux.get_current_hitbox_x_offset(), tux.get_current_hitbox_y_offset()) * scale;

  // A rotated sprite (swimming) turns about the middle of its picture, and the hat turns with it.
  const float sprite_angle = tilted ? tux.get_angle() : 0.0f;
  Vector anchor_pos;
  if (sprite_angle != 0.0f)
  {
    const Vector half(frame_w / 2.0f, frame_h / 2.0f);
    anchor_pos = top_left + (half + rotated(a - half, sprite_angle)) * scale;
    angle += sprite_angle;
  }
  else
  {
    anchor_pos = top_left + a * scale;
  }

  const bool back = anchor.mode == BACK;
  Placement placement;
  placement.surface = back ? (left ? m_back_left : m_back) : (left ? m_side_left : m_side);
  const Vector attach = back ? BACK_ATTACH : SIDE_ATTACH;
  const Vector hat_size(static_cast<float>(placement.surface->get_width()), static_cast<float>(placement.surface->get_height()));
  const Vector hat_attach(left ? hat_size.x - attach.x : attach.x, attach.y);

  // The hat turns about its attach point, so its middle ends up here:
  const Vector middle = anchor_pos + rotated(hat_size / 2.0f - hat_attach, angle) * scale;
  placement.size = hat_size * scale;
  placement.pos = middle - placement.size / 2.0f;
  placement.angle = angle;
  return placement;
}

void
TuxHat::draw(Canvas& canvas, const Sprite& tux, const Vector& pos, int layer) const
{
  if (const auto placement = place(tux, pos))
    canvas.draw_surface(placement->surface, placement->pos, placement->angle, Color(1.0f, 1.0f, 1.0f), Blend(), layer);
}

void
TuxHat::draw_scaled(Canvas& canvas, const Sprite& tux, const Rectf& frame_rect, int layer) const
{
  const SurfacePtr frame = tux.get_current_action_surface();
  if (!frame || frame->get_width() <= 0)
    return;
  const float scale = frame_rect.get_width() / static_cast<float>(frame->get_width());

  // place() subtracts the hitbox offset; hand it the point that cancels that out.
  const Vector pos = frame_rect.p1() + Vector(tux.get_current_hitbox_x_offset(), tux.get_current_hitbox_y_offset()) * scale;
  const auto placement = place(tux, pos, scale, false);
  if (!placement)
    return;

  // draw_surface_scaled cannot turn the picture; an upright hat is close enough for a still preview.
  canvas.draw_surface_scaled(placement->surface, Rectf(placement->pos, Sizef(placement->size.x, placement->size.y)), layer);
}
