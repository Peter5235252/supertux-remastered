//  SuperTux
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

#ifndef HEADER_SUPERTUX_COLLISION_LINE_TRAVERSAL_HPP
#define HEADER_SUPERTUX_COLLISION_LINE_TRAVERSAL_HPP

#include <cmath>
#include <limits>

#include "math/vector.hpp"

namespace collision {

/** Visits every grid cell the segment start-end passes through, in order from
    start to end (Amanatides & Woo voxel traversal / DDA).

    @param origin     Position of the corner of cell (0, 0) in world space.
    @param cell_size  Edge length of a (square) cell.
    @param visit      Called as visit(int cell_x, int cell_y); return true to stop.
    @return true if visit() stopped the traversal, false if the end was reached.

    Cells are visited even when the start or end lies outside any "valid" area;
    the caller decides what to do with them. A zero-length segment visits the
    single cell containing the point. */
template<typename Visitor>
bool traverse_line_cells(const Vector& start, const Vector& end,
                         const Vector& origin, float cell_size, Visitor&& visit)
{
  const float sx = (start.x - origin.x) / cell_size;
  const float sy = (start.y - origin.y) / cell_size;
  const float ex = (end.x - origin.x) / cell_size;
  const float ey = (end.y - origin.y) / cell_size;

  int x = static_cast<int>(std::floor(sx));
  int y = static_cast<int>(std::floor(sy));
  const int end_x = static_cast<int>(std::floor(ex));
  const int end_y = static_cast<int>(std::floor(ey));

  const float dx = ex - sx;
  const float dy = ey - sy;
  const int step_x = dx > 0.f ? 1 : (dx < 0.f ? -1 : 0);
  const int step_y = dy > 0.f ? 1 : (dy < 0.f ? -1 : 0);

  const float inf = std::numeric_limits<float>::infinity();
  // Parameter t (0 at start, 1 at end) at which the segment crosses the next
  // vertical / horizontal cell border, and the t increment per whole cell.
  float t_max_x = inf, t_max_y = inf, t_delta_x = inf, t_delta_y = inf;
  if (step_x != 0)
  {
    t_max_x = ((step_x > 0 ? static_cast<float>(x + 1) : static_cast<float>(x)) - sx) / dx;
    t_delta_x = 1.f / std::fabs(dx);
  }
  if (step_y != 0)
  {
    t_max_y = ((step_y > 0 ? static_cast<float>(y + 1) : static_cast<float>(y)) - sy) / dy;
    t_delta_y = 1.f / std::fabs(dy);
  }

  // A segment crosses at most |dx cells| + |dy cells| + 1 cells; the explicit
  // bound protects against float rounding stepping past the end cell.
  int remaining = std::abs(end_x - x) + std::abs(end_y - y) + 1;
  while (remaining-- > 0)
  {
    if (visit(x, y)) return true;
    if (x == end_x && y == end_y) break;

    if (t_max_x < t_max_y)
    {
      x += step_x;
      t_max_x += t_delta_x;
    }
    else
    {
      y += step_y;
      t_max_y += t_delta_y;
    }
  }
  return false;
}

} // namespace collision

#endif

/* EOF */
