#ifndef VISTA_LAYOUT_H
#define VISTA_LAYOUT_H

#include <vector>

namespace vista
{

struct Rect
{
  int left = 0, top = 0, right = 0, bottom = 0;

  int width () const { return right - left; }
  int height () const { return bottom - top; }

  bool operator== (const Rect &o) const
  {
    return left == o.left && top == o.top && right == o.right && bottom == o.bottom;
  }
};

/* GNOME-style "natural" layout, after UnalignedLayoutStrategy in
 * gnome-shell: windows are packed into balanced rows that keep their aspect
 * ratios, and the row count that gives the largest scale wins.
 *
 * Lays out windows, given their current screen rects, inside `area`,
 * keeping at least `gap` pixels between slots. Returns one slot per window,
 * in the same order. Windows are never scaled above 1.0. */
std::vector<Rect> layout (const std::vector<Rect> &items, const Rect &area, int gap);

}

#endif
