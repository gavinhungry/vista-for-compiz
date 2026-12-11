#include "nav.h"

#include <cmath>
#include <limits>

namespace vista
{

std::vector<int>
layoutOrder (const std::vector<RectF> &slots, float gap)
{
  std::vector<int> order;
  for (int i = 0; i < (int) slots.size (); i++)
    order.push_back (i);
  float sameRow = gap / 2;
  std::stable_sort (order.begin (), order.end (), [&] (int a, int b) {
    float ca = slots[a].centreY (), cb = slots[b].centreY ();
    if (std::fabs (ca - cb) < sameRow)
      return slots[a].x < slots[b].x;
    return ca < cb;
  });
  return order;
}

int
neighbour (const std::vector<RectF> &slots, int from, Direction direction, float gap)
{
  float fx = slots[from].centreX (), fy = slots[from].centreY ();
  float sameRow = gap / 2;
  int best = -1;

  if (direction == Direction::Left || direction == Direction::Right)
  {
    float sign = direction == Direction::Right ? 1 : -1;
    float bestDistance = std::numeric_limits<float>::infinity ();
    for (int i = 0; i < (int) slots.size (); i++)
    {
      float dx = (slots[i].centreX () - fx) * sign;
      float dy = slots[i].centreY () - fy;
      if (i != from && std::fabs (dy) < sameRow && dx > 0 && dx < bestDistance)
      {
        best = i;
        bestDistance = dx;
      }
    }
    return best;
  }

  float sign = direction == Direction::Down ? 1 : -1;
  float nearestRow = std::numeric_limits<float>::infinity ();
  for (int i = 0; i < (int) slots.size (); i++)
  {
    float dy = (slots[i].centreY () - fy) * sign;
    if (i != from && dy >= sameRow)
      nearestRow = std::min (nearestRow, dy);
  }
  float bestDistance = std::numeric_limits<float>::infinity ();
  for (int i = 0; i < (int) slots.size (); i++)
  {
    float dy = (slots[i].centreY () - fy) * sign;
    float dx = std::fabs (slots[i].centreX () - fx);
    if (i != from && dy >= sameRow && dy - nearestRow < sameRow && dx < bestDistance)
    {
      best = i;
      bestDistance = dx;
    }
  }
  return best;
}

int
entryPoint (const std::vector<RectF> &slots, float gap, float middle)
{
  std::vector<int> order = layoutOrder (slots, gap);
  if (order.empty ())
    return -1;

  float top = slots[order[0]].centreY ();
  int best = -1;
  float bestDistance = std::numeric_limits<float>::infinity ();
  /* Layout order lists the top row first, left to right. */
  for (int i : order)
  {
    if (std::fabs (slots[i].centreY () - top) >= gap / 2)
      break;
    float d = std::fabs (slots[i].centreX () - middle);
    if (d < bestDistance)
    {
      best = i;
      bestDistance = d;
    }
  }
  return best;
}

}
