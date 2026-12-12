#include "layout.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace vista
{

namespace
{

typedef std::vector<std::vector<size_t>> Rows;

/* Splits the top-to-bottom order into rows of roughly equal total width. */
Rows
fillRows (const std::vector<Rect> &items, const std::vector<size_t> &order,
          size_t numRows, double totalWidth)
{
  double ideal = totalWidth / numRows;

  Rows rows (numRows);
  size_t row = 0;
  double rowWidth = 0;
  for (size_t i : order)
  {
    double w = items[i].width ();
    /* Start the next row if adding this window would overshoot the ideal
     * width by more than leaving the row short. */
    if (!rows[row].empty () && row + 1 < numRows &&
        rowWidth + w - ideal > ideal - rowWidth)
    {
      row++;
      rowWidth = 0;
    }
    rows[row].push_back (i);
    rowWidth += w;
  }

  rows.erase (std::remove_if (rows.begin (), rows.end (),
                              [] (const std::vector<size_t> &r) { return r.empty (); }),
              rows.end ());
  return rows;
}

double
rowHeight (const std::vector<Rect> &items, const std::vector<size_t> &row)
{
  int h = 0;
  for (size_t i : row)
    h = std::max (h, items[i].height ());
  return h;
}

/* The largest scale at which every row fits the area, gaps included. */
double
fitScale (const std::vector<Rect> &items, const Rows &rows, const Rect &area, double gap)
{
  double scale = std::numeric_limits<double>::infinity ();
  for (const std::vector<size_t> &row : rows)
  {
    double width = 0;
    for (size_t i : row)
      width += items[i].width ();
    double avail = area.width () - gap * (row.size () - 1);
    scale = std::min (scale, avail / width);
  }
  double height = 0;
  for (const std::vector<size_t> &row : rows)
    height += rowHeight (items, row);
  double avail = area.height () - gap * (rows.size () - 1);
  return std::max (std::min (scale, avail / height), 0.0);
}

std::vector<Rect>
place (const std::vector<Rect> &items, const Rows &rows, double scale,
       const Rect &area, double gap)
{
  std::vector<Rect> slots (items.size ());
  std::vector<double> heights;
  double totalHeight = gap * (rows.size () - 1);
  for (const std::vector<size_t> &row : rows)
  {
    heights.push_back (rowHeight (items, row) * scale);
    totalHeight += heights.back ();
  }
  double y = area.top + (area.height () - totalHeight) / 2;

  for (size_t r = 0; r < rows.size (); r++)
  {
    const std::vector<size_t> &row = rows[r];
    double h = heights[r];
    double width = gap * (row.size () - 1);
    for (size_t i : row)
      width += items[i].width () * scale;
    double x = area.left + (area.width () - width) / 2;
    for (size_t i : row)
    {
      double w = items[i].width () * scale;
      double ih = items[i].height () * scale;
      double top = y + (h - ih) / 2;
      slots[i] = Rect { (int) std::round (x), (int) std::round (top),
                        (int) std::round (x + w), (int) std::round (top + ih) };
      x += w + gap;
    }
    y += h + gap;
  }
  return slots;
}

}

std::vector<Rect>
layout (const std::vector<Rect> &items, const Rect &area, int gap)
{
  if (items.empty () || area.width () <= 0 || area.height () <= 0)
    return std::vector<Rect> ();

  std::vector<size_t> order (items.size ());
  std::iota (order.begin (), order.end (), 0);
  std::stable_sort (order.begin (), order.end (), [&] (size_t a, size_t b) {
    return items[a].top + items[a].bottom < items[b].top + items[b].bottom;
  });
  double totalWidth = 0;
  for (const Rect &it : items)
    totalWidth += it.width ();

  double bestScale = -1;
  Rows best;
  for (size_t numRows = 1; numRows <= items.size (); numRows++)
  {
    Rows rows = fillRows (items, order, numRows, totalWidth);
    double scale = fitScale (items, rows, area, gap);
    /* Strictly better only, so ties keep the smaller row count. */
    if (best.empty () || scale > bestScale + 1e-9)
    {
      bestScale = scale;
      best = std::move (rows);
    }
  }
  /* Horizontal order only matters for placement, not for fitting. */
  for (std::vector<size_t> &row : best)
  {
    std::stable_sort (row.begin (), row.end (), [&] (size_t a, size_t b) {
      return items[a].left + items[a].right < items[b].left + items[b].right;
    });
  }
  return place (items, best, std::min (bestScale, 1.0), area, gap);
}

}
