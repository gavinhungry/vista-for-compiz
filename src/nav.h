#ifndef VISTA_NAV_H
#define VISTA_NAV_H

#include <vector>

#include "geometry.h"

namespace vista
{

/* Moving the keyboard selection between slots in the grid. Slots in a row
 * share a centre line, give or take `gap` / 2. */

enum class Direction
{
  Left,
  Right,
  Up,
  Down,
};

/* Slots in layout order: rows top to bottom, each left to right. */
std::vector<int> layoutOrder (const std::vector<RectF> &slots, float gap);

/* The nearest slot from `from` in `direction`, or -1. Left and Right stay
 * within the row; Up and Down go to the nearest row, then the horizontally
 * closest slot in it. */
int neighbour (const std::vector<RectF> &slots, int from, Direction direction, float gap);

/* Where the keyboard enters the grid: the top-row slot nearest `middle`,
 * the centre of the area, or -1 if there are none. Ties go to the left. */
int entryPoint (const std::vector<RectF> &slots, float gap, float middle);

}

#endif
