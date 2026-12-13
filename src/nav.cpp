#include "nav.h"

#include <cmath>
#include <limits>
#include <tuple>

namespace vista
{

std::vector<int>
layoutOrder (const Layout &grid)
{
  std::vector<int> order;
  order.reserve (grid.slots.size ());
  for (const auto &line : grid.lines)
    order.insert (order.end (), line.begin (), line.end ());
  return order;
}

int
neighbor (const Layout &grid, int from, Direction direction)
{
  bool horizontal = direction == Direction::Left || direction == Direction::Right;
  int step = direction == Direction::Left || direction == Direction::Up ? -1 : 1;
  for (int i = 0; i < (int) grid.lines.size (); i++)
  {
    const auto &line = grid.lines[i];
    auto pos = std::find (line.begin (), line.end (), (size_t) from);
    if (pos == line.end ())
      continue;
    if (horizontal != grid.columns)
    {
      int next = (pos - line.begin ()) + step;
      return next < 0 || next >= (int) line.size () ? -1 : (int) line[next];
    }

    if (i + step < 0 || i + step >= (int) grid.lines.size ())
      return -1;
    /* Across lines, favor overlap, then the closest perpendicular center
     * and nearest facing edge. Visual order breaks ties to the left or above. */
    const Rect &a = grid.slots[from];
    auto rank = [&] (size_t index) {
      const Rect &b = grid.slots[index];
      int lo = horizontal ? b.top : b.left;
      int hi = horizontal ? b.bottom : b.right;
      int start = horizontal ? a.top : a.left;
      int end = horizontal ? a.bottom : a.right;
      int distance = horizontal ? (step > 0 ? b.left - a.right : a.left - b.right)
                                : (step > 0 ? b.top - a.bottom : a.top - b.bottom);
      return std::make_tuple (hi <= start || lo >= end,
                              std::abs (lo + hi - start - end), distance);
    };
    const auto &adjacent = grid.lines[i + step];
    return *std::min_element (adjacent.begin (), adjacent.end (),
                              [&] (size_t x, size_t y) { return rank (x) < rank (y); });
  }
  return -1;
}

int
entryPoint (const Layout &grid, float middle)
{
  int best = -1;
  float bestDistance = std::numeric_limits<float>::infinity ();
  for (const auto &line : grid.lines)
  {
    for (size_t i : line)
    {
      const Rect &r = grid.slots[i];
      float d = std::fabs ((r.left + r.right) / 2.0f - middle);
      if (d < bestDistance)
      {
        best = i;
        bestDistance = d;
      }
      if (grid.columns)
        break;
    }
    if (!grid.columns)
      break;
  }
  return best;
}

}
