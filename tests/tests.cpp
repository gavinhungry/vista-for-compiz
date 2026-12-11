/* Unit tests for the parts of the plugin that don't need Compiz. */

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <set>
#include <vector>

#include "anim.h"
#include "layout.h"
#include "nav.h"

using namespace vista;

namespace
{

int failures = 0;

#define CHECK(cond)                                                        \
  do                                                                       \
  {                                                                        \
    if (!(cond))                                                           \
    {                                                                      \
      std::printf ("%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                          \
    }                                                                      \
  } while (0)

Rect
item (int left, int top, int w, int h)
{
  return Rect { left, top, left + w, top + h };
}

const Rect AREA { 0, 0, 3440, 1440 };

bool
overlaps (const Rect &a, const Rect &b)
{
  return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

void
layoutEmpty ()
{
  CHECK (layout ({}, AREA, 32).empty ());
}

void
smallWindowIsNotUpscaled ()
{
  std::vector<Rect> slots = layout ({ item (10, 10, 400, 300) }, AREA, 32);
  CHECK (slots[0].width () == 400);
  CHECK (slots[0].height () == 300);
  /* Centred. */
  CHECK (slots[0].left == (3440 - 400) / 2);
  CHECK (slots[0].top == (1440 - 300) / 2);
}

void
slotsFitAndDoNotOverlap ()
{
  std::vector<Rect> items {
    item (8, 8, 1711, 1376),   item (2584, 8, 848, 1376), item (1727, 8, 849, 1376),
    item (429, 116, 1595, 1140), item (100, 100, 800, 600), item (900, 700, 1200, 700),
  };
  std::vector<Rect> slots = layout (items, AREA, 32);
  CHECK (slots.size () == items.size ());
  for (size_t i = 0; i < slots.size (); i++)
  {
    const Rect &a = slots[i];
    CHECK (a.left >= AREA.left && a.right <= AREA.right);
    CHECK (a.top >= AREA.top && a.bottom <= AREA.bottom);
    for (size_t j = i + 1; j < slots.size (); j++)
      CHECK (!overlaps (a, slots[j]));
  }
}

void
aspectRatioIsKept ()
{
  std::vector<Rect> items { item (0, 0, 1600, 900), item (1600, 0, 900, 1200) };
  std::vector<Rect> slots = layout (items, AREA, 32);
  for (size_t i = 0; i < items.size (); i++)
  {
    double want = (double) items[i].width () / items[i].height ();
    double got = (double) slots[i].width () / slots[i].height ();
    CHECK (std::fabs (want - got) < 0.01);
  }
}

void
rowOrderFollowsScreenPosition ()
{
  /* Side by side on screen: should stay left-to-right in one row. */
  std::vector<Rect> items { item (1700, 0, 1700, 1400), item (0, 0, 1700, 1400) };
  std::vector<Rect> slots = layout (items, AREA, 32);
  CHECK (slots[0].top == slots[1].top);
  CHECK (slots[1].left < slots[0].left);
}

void
manyWindowsUseSeveralRows ()
{
  std::vector<Rect> items;
  for (int i = 0; i < 9; i++)
    items.push_back (item (i * 50, i * 50, 1600, 1000));
  std::set<int> tops;
  for (const Rect &s : layout (items, AREA, 32))
    tops.insert (s.top);
  CHECK (tops.size () > 1);
}

void
fadeEasesAndRetargets ()
{
  Clock::time_point t0 = Clock::now ();
  auto at = [&] (double s) {
    return t0 + std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> (s));
  };
  Fade f;
  f.retarget (1, true, 0.25f, t0);
  CHECK (f.current (t0) == 0);
  CHECK (f.current (at (0.125)) > 0.5f);
  CHECK (f.current (at (0.25)) == 1);
  CHECK (f.done (at (0.25)));

  /* Reversing halfway takes only the distance back. */
  float mid = f.current (at (0.1));
  f.retarget (0, true, 0.25f, at (0.1));
  CHECK (std::fabs (f.length () - 0.25f * mid) < 1e-5f);
  CHECK (f.current (at (0.1)) == mid);

  Fade g;
  g.retarget (1, false, 0.25f, t0);
  CHECK (g.current (t0) == 1);
}

void
passiveFadeHasIndependentEndpoints ()
{
  CHECK (detailAlpha (1, true, 0, 0.25f) == 1);
  CHECK (detailAlpha (1, true, 0.07f, 0.25f) == 0);
  CHECK (detailAlpha (0, false, 0.09f, 0.25f) == 0);
  float landing = detailAlpha (0, false, 0.16f, 0.25f);
  CHECK (std::fabs (landing - 0.4f) < 0.001f);
  CHECK (detailAlpha (landing, true, 0, 0.01f) == landing);
  CHECK (detailAlpha (landing, true, 0.01f, 0.01f) == 0);
  CHECK (detailAlpha (landing, false, 0, 0.01f) == landing);
  CHECK (detailAlpha (landing, false, 0.01f, 0.01f) == 1);
}

/* Three on top, two below:
 *   0 1 2
 *    3 4   */
std::vector<RectF>
grid ()
{
  return {
    RectF (0, 0, 100, 100), RectF (150, 10, 100, 80), RectF (300, 0, 100, 100),
    RectF (300 - 50, 200, 100, 100), RectF (50, 200, 100, 100),
  };
}

void
layoutOrderIsRowsThenColumns ()
{
  std::vector<int> order = layoutOrder (grid (), 24);
  CHECK ((order == std::vector<int> { 0, 1, 2, 4, 3 }));
}

void
neighboursStayInRowOrFindNearestRow ()
{
  std::vector<RectF> g = grid ();
  CHECK (neighbour (g, 0, Direction::Right, 24) == 1);
  CHECK (neighbour (g, 1, Direction::Left, 24) == 0);
  CHECK (neighbour (g, 0, Direction::Left, 24) == -1);
  CHECK (neighbour (g, 2, Direction::Right, 24) == -1);
  /* Down from the top left goes to the closer of the bottom row. */
  CHECK (neighbour (g, 0, Direction::Down, 24) == 4);
  CHECK (neighbour (g, 2, Direction::Down, 24) == 3);
  CHECK (neighbour (g, 3, Direction::Up, 24) == 2);
  CHECK (neighbour (g, 0, Direction::Up, 24) == -1);
  CHECK (neighbour (g, 4, Direction::Down, 24) == -1);
}

void
entryIsTopRowNearestTheMiddle ()
{
  CHECK (entryPoint (grid (), 24, 200) == 1);
  CHECK (entryPoint (grid (), 24, 0) == 0);
  CHECK (entryPoint ({}, 24, 0) == -1);
}

}

int
main ()
{
  std::vector<std::function<void ()>> tests {
    layoutEmpty,
    smallWindowIsNotUpscaled,
    slotsFitAndDoNotOverlap,
    aspectRatioIsKept,
    rowOrderFollowsScreenPosition,
    manyWindowsUseSeveralRows,
    fadeEasesAndRetargets,
    passiveFadeHasIndependentEndpoints,
    layoutOrderIsRowsThenColumns,
    neighboursStayInRowOrFindNearestRow,
    entryIsTopRowNearestTheMiddle,
  };
  for (auto &test : tests)
    test ();
  if (failures)
    std::printf ("%d failures\n", failures);
  else
    std::printf ("all %zu tests passed\n", tests.size ());
  return failures ? 1 : 0;
}
