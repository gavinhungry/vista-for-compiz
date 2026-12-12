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

struct Fit
{
  Rows rows;
  double scale = -1;
};

/* Keep the familiar arrangement unless regrouping buys at least 2%
 * in preview size. Extra space above native size doesn't count. */
bool
better (const Fit &candidate, const Fit &current)
{
  return std::min (candidate.scale, 1.0) > std::min (current.scale, 1.0) * 1.02;
}

Fit
fitRows (const std::vector<Rect> &items, const Rect &area, int gap)
{
  std::vector<size_t> order (items.size ());
  std::iota (order.begin (), order.end (), 0);
  std::stable_sort (order.begin (), order.end (), [&] (size_t a, size_t b) {
    return items[a].top + items[a].bottom < items[b].top + items[b].bottom;
  });
  double totalWidth = 0;
  for (const Rect &it : items)
    totalWidth += it.width ();

  auto fit = [&] {
    Fit best;
    for (size_t n = 1; n <= items.size (); n++)
    {
      Rows rows = fillRows (items, order, n, totalWidth);
      double scale = fitScale (items, rows, area, gap);
      if (scale > best.scale + 1e-9)
        best = Fit { std::move (rows), scale };
    }
    return best;
  };
  Fit best = fit ();
  if (best.scale >= 1 || items.size () < 3)
    return best;

  /* A tall window between two shorter ones can split a useful pair.
   * Try grouping by height, then put the rows back in screen order. */
  std::stable_sort (order.begin (), order.end (), [&] (size_t a, size_t b) {
    return items[a].height () > items[b].height ();
  });
  Fit grouped = fit ();
  if (!better (grouped, best))
    return best;
  auto center = [&] (const std::vector<size_t> &row) {
    double sum = 0;
    for (size_t i : row)
      sum += items[i].top + items[i].bottom;
    return sum / row.size ();
  };
  std::stable_sort (grouped.rows.begin (), grouped.rows.end (),
                    [&] (const auto &a, const auto &b) { return center (a) < center (b); });
  return grouped;
}

Rect
transpose (const Rect &r)
{
  return Rect { r.top, r.left, r.bottom, r.right };
}

}

Layout
layout (const std::vector<Rect> &items, const Rect &area, int gap)
{
  if (items.empty () || area.width () <= 0 || area.height () <= 0)
    return {};

  Fit best = fitRows (items, area, gap);
  std::vector<Rect> turned;
  bool columns = false;
  if (best.scale < 1 && items.size () >= 3)
  {
    turned.reserve (items.size ());
    for (const Rect &r : items)
      turned.push_back (transpose (r));
    Fit other = fitRows (turned, transpose (area), gap);
    if (better (other, best))
    {
      best = std::move (other);
      columns = true;
    }
  }
  const auto &frames = columns ? turned : items;
  /* Horizontal order only matters for placement, not for fitting. */
  for (std::vector<size_t> &row : best.rows)
  {
    std::stable_sort (row.begin (), row.end (), [&] (size_t a, size_t b) {
      return frames[a].left + frames[a].right < frames[b].left + frames[b].right;
    });
  }
  auto slots = place (frames, best.rows, std::min (best.scale, 1.0),
                      columns ? transpose (area) : area, gap);
  for (Rect &r : slots)
  {
    if (columns)
      r = transpose (r);
    if (r.width () > 0 && r.height () > 0)
      continue;
    /* Give up spacing before letting a preview round down to nothing. */
    if (gap > 0)
      return layout (items, area, gap / 2);
    r.left = std::min (r.left, area.right - 1);
    r.top = std::min (r.top, area.bottom - 1);
    r.right = std::max (r.right, r.left + 1);
    r.bottom = std::max (r.bottom, r.top + 1);
  }
  return { std::move (slots), std::move (best.rows), columns };
}

}
