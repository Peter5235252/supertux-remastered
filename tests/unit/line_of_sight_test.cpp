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

#include <gtest/gtest.h>

#include <cstdlib>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "collision/collision.hpp"
#include "collision/line_traversal.hpp"
#include "math/rectf.hpp"
#include "math/vector.hpp"

namespace {

using Cell = std::pair<int, int>;

/** A small tile grid ('#' is solid) walked with the same DDA as the sector's
    line-of-sight raycast. Tiles are 32 px. */
class Grid
{
public:
  explicit Grid(std::vector<const char*> rows, Vector origin = Vector(0.f, 0.f)) :
    m_rows(std::move(rows)), m_origin(origin) {}

  bool solid(int x, int y) const
  {
    if (y < 0 || y >= static_cast<int>(m_rows.size())) return false;
    const std::string row = m_rows[static_cast<size_t>(y)];
    if (x < 0 || x >= static_cast<int>(row.size())) return false;
    return row[static_cast<size_t>(x)] == '#';
  }

  /** Returns true if a solid tile lies on the segment. */
  bool blocked(Vector a, Vector b) const
  {
    return collision::traverse_line_cells(a, b, m_origin, 32.f,
      [this](int x, int y) { return solid(x, y); });
  }

  std::vector<Cell> visited(Vector a, Vector b) const
  {
    std::vector<Cell> out;
    collision::traverse_line_cells(a, b, m_origin, 32.f,
      [&out](int x, int y) { out.emplace_back(x, y); return false; });
    return out;
  }

private:
  std::vector<const char*> m_rows;
  Vector m_origin;
};

Vector center(int x, int y) { return Vector(x * 32.f + 16.f, y * 32.f + 16.f); }

} // namespace

TEST(LineOfSight, clear_line)
{
  Grid g({ ".....",
           ".....",
           "#####" });
  EXPECT_FALSE(g.blocked(center(0, 0), center(4, 0)));
  EXPECT_FALSE(g.blocked(center(0, 0), center(4, 1)));
}

TEST(LineOfSight, blocked_line)
{
  Grid g({ ".....",
           "..#..",
           "....." });
  EXPECT_TRUE(g.blocked(center(0, 1), center(4, 1)));
  EXPECT_TRUE(g.blocked(center(4, 1), center(0, 1)));
  // Diagonal through the solid middle tile.
  EXPECT_TRUE(g.blocked(center(0, 0), center(4, 2)));
}

TEST(LineOfSight, old_rectangle_sampling_false_positive_is_gone)
{
  // The old code tested every tile in the bounding rectangle of the segment.
  // A diagonal from the top-left to the bottom-right must not be blocked by a
  // solid tile in the bottom-left or top-right corner of that rectangle.
  Grid g({ "..#",
           "...",
           "#.." });
  EXPECT_FALSE(g.blocked(Vector(1.f, 1.f), Vector(95.f, 95.f)));
}

TEST(LineOfSight, diagonal_past_a_corner)
{
  // A shallow line that stays above the solid tile's top edge is clear, one
  // that dips into it is blocked.
  Grid g({ "....",
           "..#.",
           "...." });
  EXPECT_FALSE(g.blocked(Vector(0.f, 10.f), Vector(127.f, 34.f)));  // y < 32 (tile top) while x is in 64..96
  EXPECT_TRUE(g.blocked(Vector(0.f, 10.f), Vector(127.f, 100.f)));  // crosses tile (2,1)
}

TEST(LineOfSight, start_or_end_inside_solid)
{
  Grid g({ "...",
           ".#.",
           "..." });
  EXPECT_TRUE(g.blocked(center(1, 1), center(2, 1)));  // start inside
  EXPECT_TRUE(g.blocked(center(0, 1), center(1, 1)));  // end inside
  EXPECT_TRUE(g.blocked(center(1, 1), center(1, 1)));  // zero-length, inside
  EXPECT_FALSE(g.blocked(center(0, 0), center(0, 0))); // zero-length, free
}

TEST(LineOfSight, visits_cells_in_order_without_gaps)
{
  Grid g({ "." });
  const auto cells = g.visited(Vector(5.f, 5.f), Vector(100.f, 70.f));
  ASSERT_FALSE(cells.empty());
  EXPECT_EQ(cells.front(), Cell(0, 0));
  EXPECT_EQ(cells.back(), Cell(3, 2));
  for (size_t i = 1; i < cells.size(); ++i)
  {
    const int step = std::abs(cells[i].first - cells[i - 1].first) +
                     std::abs(cells[i].second - cells[i - 1].second);
    EXPECT_EQ(step, 1);  // 4-connected, no skipped or repeated cells
  }
  // Backwards visits the same set of cells.
  const auto back = g.visited(Vector(100.f, 70.f), Vector(5.f, 5.f));
  EXPECT_EQ(std::set<Cell>(cells.begin(), cells.end()),
            std::set<Cell>(back.begin(), back.end()));
}

TEST(LineOfSight, honors_tilemap_offset)
{
  Grid g({ ".#." }, Vector(100.f, 200.f));
  EXPECT_TRUE(g.blocked(Vector(100.f, 210.f), Vector(196.f, 210.f)));
  EXPECT_FALSE(g.blocked(Vector(100.f, 210.f), Vector(131.f, 210.f)));
  EXPECT_FALSE(g.blocked(Vector(100.f, 100.f), Vector(196.f, 100.f)));  // above the map
}

TEST(LineOfSight, segment_vs_rect)
{
  const Rectf r(10.f, 10.f, 20.f, 20.f);
  EXPECT_TRUE(collision::intersects_line(r, Vector(0.f, 15.f), Vector(30.f, 15.f)));   // through
  EXPECT_FALSE(collision::intersects_line(r, Vector(0.f, 5.f), Vector(30.f, 5.f)));    // above
  EXPECT_FALSE(collision::intersects_line(r, Vector(0.f, 15.f), Vector(9.f, 15.f)));   // stops short
  EXPECT_TRUE(collision::intersects_line(r, Vector(12.f, 12.f), Vector(18.f, 18.f)));  // fully inside
  EXPECT_TRUE(collision::intersects_line(r, Vector(15.f, 15.f), Vector(40.f, 40.f)));  // starts inside
  EXPECT_TRUE(collision::intersects_line(r, Vector(0.f, 0.f), Vector(15.f, 15.f)));    // ends inside
  EXPECT_FALSE(collision::intersects_line(r, Vector(0.f, 9.f), Vector(9.f, 0.f)));     // diagonal misses corner
  EXPECT_TRUE(collision::intersects_line(r, Vector(15.f, 0.f), Vector(15.f, 30.f)));   // vertical
}

/* EOF */
