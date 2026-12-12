#ifndef VISTA_LAYOUT_H
#define VISTA_LAYOUT_H

#include <cstddef>
#include <vector>

#include "geometry.h"

namespace vista
{

/* Slots stay in input order. Lines hold their indices in visual order,
 * so navigation can follow the chosen rows or columns exactly. */
struct Layout
{
  std::vector<Rect> slots;
  std::vector<std::vector<size_t>> lines;
  bool columns = false;
};

/* Pack windows into balanced rows or columns inside `area`, preserving
 * aspect ratios and a common scale no larger than 1. */
Layout layout (const std::vector<Rect> &items, const Rect &area, int gap);

}

#endif
