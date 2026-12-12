#ifndef VISTA_NAV_H
#define VISTA_NAV_H

#include <vector>

#include "layout.h"

namespace vista
{

enum class Direction
{
  Left,
  Right,
  Up,
  Down,
};

/* Traverse each row left to right, or each column top to bottom. */
std::vector<int> layoutOrder (const Layout &grid);

/* Follow the current line or cross to the best-aligned slot on the next
 * line. Returns -1 at the edge of the grid. */
int neighbor (const Layout &grid, int from, Direction direction);

/* The topmost choices are the first row, or the head of each column. */
int entryPoint (const Layout &grid, float middle);

}

#endif
