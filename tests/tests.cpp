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
#include "search.h"
#include "typing.h"

#include <xkbcommon/xkbcommon-keysyms.h>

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
  CHECK (layout ({}, AREA, 32).slots.empty ());
}

void
smallWindowIsNotUpscaled ()
{
  std::vector<Rect> slots = layout ({ item (10, 10, 400, 300) }, AREA, 32).slots;
  CHECK (slots[0].width () == 400);
  CHECK (slots[0].height () == 300);
  /* Centered. */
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
  std::vector<Rect> slots = layout (items, AREA, 32).slots;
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
crowdedGridKeepsVisibleSlots ()
{
  std::vector<Rect> items (40, item (0, 0, 800, 600));
  Rect area { 10, 20, 106, 92 };
  Layout g = layout (items, area, 24);
  CHECK (g.slots.size () == items.size ());
  for (size_t i = 0; i < g.slots.size (); i++)
  {
    const Rect &r = g.slots[i];
    CHECK (r.width () > 0 && r.height () > 0);
    CHECK (r.left >= area.left && r.right <= area.right);
    CHECK (r.top >= area.top && r.bottom <= area.bottom);
    for (size_t j = 0; j < i; j++)
      CHECK (!overlaps (r, g.slots[j]));
  }
}

void
aspectRatioIsKept ()
{
  std::vector<Rect> items { item (0, 0, 1600, 900), item (1600, 0, 900, 1200) };
  std::vector<Rect> slots = layout (items, AREA, 32).slots;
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
  std::vector<Rect> slots = layout (items, AREA, 32).slots;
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
  for (const Rect &s : layout (items, AREA, 32).slots)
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
panelFadeFollowsTransitionLinearly ()
{
  Clock::time_point start = Clock::now ();
  auto mid = start + std::chrono::milliseconds (125);
  auto end = start + std::chrono::milliseconds (250);
  Fade openness (0);
  openness.retarget (1, true, 0.25f, start);
  CHECK (detailAlpha (1, openness, mid) == 0.5f);
  CHECK (detailAlpha (1, openness, end) == 0);
  openness.retarget (0, true, 0.25f, end);
  auto reverse = end + std::chrono::milliseconds (125);
  float alpha = detailAlpha (0, openness, reverse);
  CHECK (alpha == 0.5f);
  openness.retarget (1, true, 0.25f, reverse);
  CHECK (detailAlpha (alpha, openness, reverse) == alpha);
  /* Halfway through closing, eased openness is 1/8. Reopening takes
   * 7/8 of 250 ms, even though the panel is still half visible. */
  auto reopened = reverse + std::chrono::milliseconds (219);
  CHECK (detailAlpha (alpha, openness, reopened) == 0);
  openness.retarget (0, false, 0.25f, reopened);
  CHECK (detailAlpha (0, openness, reopened) == 1);
}

/* Three on top, two below:
 *   0 1 2
 *    3 4   */
Layout
grid ()
{
  return {
    { item (0, 0, 100, 100), item (150, 10, 100, 80), item (300, 0, 100, 100),
      item (250, 200, 100, 100), item (50, 200, 100, 100) },
    { { 0, 1, 2 }, { 4, 3 } },
  };
}

void
layoutOrderIsRowsThenColumns ()
{
  std::vector<int> order = layoutOrder (grid ());
  CHECK ((order == std::vector<int> { 0, 1, 2, 4, 3 }));
}

void
neighborsStayInRowOrFindNearestRow ()
{
  Layout g = grid ();
  CHECK (neighbor (g, 0, Direction::Right) == 1);
  CHECK (neighbor (g, 1, Direction::Left) == 0);
  CHECK (neighbor (g, 0, Direction::Left) == -1);
  CHECK (neighbor (g, 2, Direction::Right) == -1);
  /* Down from the top left goes to the closer of the bottom row. */
  CHECK (neighbor (g, 0, Direction::Down) == 4);
  CHECK (neighbor (g, 2, Direction::Down) == 3);
  CHECK (neighbor (g, 3, Direction::Up) == 2);
  CHECK (neighbor (g, 0, Direction::Up) == -1);
  CHECK (neighbor (g, 4, Direction::Down) == -1);
}

void
neighborsPreferCenterAlignment ()
{
  Layout right {
    { { 0, 0, 500, 800 }, { 624, 0, 924, 500 }, { 524, 524, 1024, 800 } },
    { { 0 }, { 1, 2 } }, true
  };
  /* The narrower preview is better aligned, even when it's below. */
  CHECK (neighbor (right, 0, Direction::Right) == 1);
  Layout reflected {
    { { 0, 0, 500, 800 }, { 624, 300, 924, 800 }, { 524, 0, 1024, 276 } },
    { { 0 }, { 2, 1 } }, true
  };
  CHECK (neighbor (reflected, 0, Direction::Right) == 1);

  Layout left {
    { { 524, 0, 1024, 800 }, { 100, 0, 400, 500 }, { 0, 524, 500, 800 } },
    { { 1, 2 }, { 0 } }, true
  };
  CHECK (neighbor (left, 0, Direction::Left) == 1);

  for (Layout *g : { &right, &left })
  {
    g->columns = false;
    for (Rect &r : g->slots)
      r = Rect { r.top, r.left, r.bottom, r.right };
  }
  CHECK (neighbor (right, 0, Direction::Down) == 1);
  CHECK (neighbor (left, 0, Direction::Up) == 1);
}

void
neighborsBreakAlignmentTies ()
{
  Layout g {
    { { 0, 0, 500, 800 }, { 624, 0, 924, 388 }, { 524, 412, 1024, 800 } },
    { { 0 }, { 1, 2 } }, true
  };
  /* Equal center distances favor the nearer edge, then visual order. */
  CHECK (neighbor (g, 0, Direction::Right) == 2);
  g.slots[1] = Rect { 524, 0, 1024, 388 };
  CHECK (neighbor (g, 0, Direction::Right) == 1);

  /* The preview with the closer center only touches the starting slot. */
  g.slots = { { 0, 190, 500, 210 }, { 524, 0, 1024, 190 }, { 524, 200, 1024, 800 } };
  CHECK (neighbor (g, 0, Direction::Right) == 2);
}

void
entryIsTopRowNearestTheMiddle ()
{
  CHECK (entryPoint (grid (), 200) == 1);
  CHECK (entryPoint (grid (), 0) == 0);
  CHECK (entryPoint ({}, 0) == -1);
}

void
ultrawideStack ()
{
  /* Even when the large window starts between the other two. */
  Layout g = layout ({ item (1800, 720, 1100, 640), item (0, 0, 2400, 1350),
                       item (400, 0, 1100, 640) }, Rect { 48, 72, 3392, 1392 }, 24);
  CHECK (g.columns);
  CHECK ((layoutOrder (g) == std::vector<int> { 1, 2, 0 }));
  const auto &s = g.slots;
  CHECK (s[1].width () > 2270 && s[0].width () > 1040);
  CHECK (s[1].right + 24 <= s[2].left);
  CHECK (s[2].bottom + 24 <= s[0].top && s[2].left == s[0].left);
  CHECK (entryPoint (g, 1720) == 1);
  CHECK (neighbor (g, 1, Direction::Right) == 2);
  CHECK (neighbor (g, 2, Direction::Down) == 0);
  CHECK (neighbor (g, 0, Direction::Up) == 2);
  CHECK (neighbor (g, 2, Direction::Left) == 1);
  CHECK (neighbor (g, 0, Direction::Left) == 1);
  CHECK (neighbor (g, 1, Direction::Down) == -1);
  CHECK (neighbor (g, 2, Direction::Up) == -1);
}

void
stackOnLeft ()
{
  Layout g = layout ({ item (1100, 0, 2400, 1350), item (0, 690, 1100, 640),
                       item (0, 0, 1100, 640) }, Rect { 0, 0, 3344, 1320 }, 24);
  CHECK (g.columns);
  CHECK ((layoutOrder (g) == std::vector<int> { 2, 1, 0 }));
  CHECK (entryPoint (g, 200) == 2);
  CHECK (neighbor (g, 1, Direction::Right) == 0);
  CHECK (neighbor (g, 0, Direction::Left) == 2);
  CHECK (neighbor (g, 0, Direction::Up) == -1);
}

void
keepRowsForMarginalGain ()
{
  /* One row fits at 99%. Stacking could recover only the last 1%. */
  Layout g = layout ({ item (0, 0, 2400, 1350), item (2300, 0, 500, 600),
                       item (2300, 640, 500, 600) }, Rect { 0, 0, 3414, 1380 }, 24);
  CHECK (!g.columns && g.lines.size () == 1);
}

void
portraitRows ()
{
  Layout g = layout ({ item (0, 0, 1350, 2400), item (720, 1800, 640, 1100),
                       item (0, 400, 640, 1100) }, Rect { 0, 0, 1320, 3344 }, 24);
  CHECK (!g.columns);
  CHECK ((layoutOrder (g) == std::vector<int> { 0, 2, 1 }));
  CHECK (g.slots[0].height () > 2270);
  CHECK (g.slots[2].right + 24 <= g.slots[1].left);
}

void
emptyQueryMatchesEverything ()
{
  WindowNames names;
  CHECK (names.matches (filterQuery ("  ")));
  names.setTitle ("Anything");
  CHECK (names.matches (filterQuery ("")));
}

void
matchesTitleIgnoringCase ()
{
  WindowNames names;
  names.setTitle ("README.md - Visual Studio Code");
  CHECK (names.matches (filterQuery ("readme")));
  CHECK (!names.matches (filterQuery ("notes")));
  names.setTitle ("Ärger.txt");
  CHECK (!names.matches (filterQuery ("readme")));
  CHECK (names.matches (filterQuery ("A\u0308RGER")));
  CHECK (names.title () == "Ärger.txt");
}

void
matchesApplicationName ()
{
  WindowNames names;
  names.addApplication ("Xfce4-terminal");
  names.addApplication ("Code");
  names.setTitle ("main.rs");
  CHECK (names.matches (filterQuery ("term")));
  CHECK (names.matches (filterQuery (" code ")));
}

std::pair<size_t, size_t>
span (size_t start, size_t end)
{
  return { start, end };
}

Field
field (const char *text)
{
  Field f;
  f.insert (text);
  return f;
}

void
typingAndBackspace ()
{
  Field f = field ("helo");
  f.moveCaret (Field::Motion::Left, false);
  f.insert ("l");
  CHECK (f.utf8 () == "hello");
  f.moveCaret (Field::Motion::End, false);
  f.backspace (false);
  CHECK (f.utf8 () == "hell");
  CHECK (f.caret () == 4);
}

void
selectionIsReplaced ()
{
  Field f = field ("hello world");
  f.moveCaret (Field::Motion::Home, false);
  f.moveCaret (Field::Motion::WordRight, true);
  CHECK (f.selection () == span (0, 5));
  f.insert ("big");
  CHECK (f.utf8 () == "big world");
  f.selectAll ();
  f.insert ("x");
  CHECK (f.utf8 () == "x");
}

void
arrowsCollapseSelection ()
{
  Field f = field ("abcd");
  f.selectAll ();
  f.moveCaret (Field::Motion::Left, false);
  CHECK (f.caret () == 0 && f.selection ().second == 0);
  f.selectAll ();
  f.moveCaret (Field::Motion::Right, false);
  CHECK (f.caret () == 4 && f.selection ().first == 4);
}

void
wordMotionAndDeletion ()
{
  Field f = field ("one two  three");
  f.moveCaret (Field::Motion::WordLeft, false);
  CHECK (f.caret () == 9);
  f.moveCaret (Field::Motion::WordLeft, false);
  CHECK (f.caret () == 4);
  f.moveCaret (Field::Motion::WordRight, false);
  CHECK (f.caret () == 7);
  f.moveCaret (Field::Motion::End, false);
  f.backspace (true);
  CHECK (f.utf8 () == "one two  ");
  f.moveCaret (Field::Motion::Home, false);
  f.del (true);
  CHECK (f.utf8 () == " two  ");
}

void
charactersNotBytes ()
{
  Field f = field ("aé😀b");
  CHECK (f.text ().size () == 4);
  f.moveCaret (Field::Motion::Left, false);
  f.backspace (false);
  CHECK (f.utf8 () == "aéb");
  CHECK (f.byteOffset (2) == 3);
  CHECK (f.charOffset (3) == 2);
  /* Control characters, like a pasted line break, are dropped. */
  f.insert ("x\ny");
  CHECK (f.utf8 () == "aéxyb");
}

void
clicksPlaceAndExtend ()
{
  Field f = field ("hello world");
  f.setCaret (3, false);
  CHECK (f.selection () == span (3, 3));
  f.setCaret (8, true);
  CHECK (f.selection () == span (3, 8));
  f.setCaret (1, true);
  CHECK (f.selection () == span (1, 3));
  f.setCaret (100, false);
  CHECK (f.caret () == 11);
}

void
doubleClickSelectsWordOrSpaces ()
{
  Field f = field ("one two  three");
  f.selectWordAt (5);
  CHECK (f.selection () == span (4, 7));
  f.selectWordAt (7);
  CHECK (f.selection () == span (7, 9));
  f.selectWordAt (14);
  CHECK (f.selection () == span (9, 14));
  f.insert ("four");
  CHECK (f.utf8 () == "one two  four");
}

void
typingPlainKeys ()
{
  Typing typing ("C");
  Typing::Result r = typing.feed (XKB_KEY_a);
  CHECK (r.typed && r.text == "a");
  r = typing.feed (XKB_KEY_udiaeresis);
  CHECK (r.typed && r.text == "ü");
  r = typing.feed (XKB_KEY_Cyrillic_zhe);
  CHECK (r.typed && r.text == "ж");
  /* Modifiers, function keys and controls type nothing. */
  CHECK (!typing.feed (XKB_KEY_Shift_L).typed);
  CHECK (!typing.feed (XKB_KEY_F5).typed);
  CHECK (!typing.feed (XKB_KEY_BackSpace).typed);
}

void
typingDeadKeysAndCompose ()
{
  Typing typing ("en_US.UTF-8");
  Typing::Result r = typing.feed (XKB_KEY_dead_acute);
  CHECK (r.typed && r.text.empty ());
  /* Shift in between doesn't break the sequence. */
  CHECK (!typing.feed (XKB_KEY_Shift_L).typed);
  r = typing.feed (XKB_KEY_E);
  CHECK (r.typed && r.text == "É");
  typing.feed (XKB_KEY_Multi_key);
  typing.feed (XKB_KEY_o);
  r = typing.feed (XKB_KEY_quotedbl);
  CHECK (r.typed && r.text == "ö");
  /* Reset drops a sequence half typed. */
  typing.feed (XKB_KEY_dead_acute);
  typing.reset ();
  r = typing.feed (XKB_KEY_e);
  CHECK (r.text == "e");
}

}

int
main ()
{
  std::vector<std::function<void ()>> tests {
    layoutEmpty,
    smallWindowIsNotUpscaled,
    slotsFitAndDoNotOverlap,
    crowdedGridKeepsVisibleSlots,
    aspectRatioIsKept,
    rowOrderFollowsScreenPosition,
    manyWindowsUseSeveralRows,
    fadeEasesAndRetargets,
    panelFadeFollowsTransitionLinearly,
    layoutOrderIsRowsThenColumns,
    neighborsStayInRowOrFindNearestRow,
    neighborsPreferCenterAlignment,
    neighborsBreakAlignmentTies,
    entryIsTopRowNearestTheMiddle,
    ultrawideStack,
    stackOnLeft,
    keepRowsForMarginalGain,
    portraitRows,
    emptyQueryMatchesEverything,
    matchesTitleIgnoringCase,
    matchesApplicationName,
    typingAndBackspace,
    selectionIsReplaced,
    arrowsCollapseSelection,
    wordMotionAndDeletion,
    charactersNotBytes,
    clicksPlaceAndExtend,
    doubleClickSelectsWordOrSpaces,
    typingPlainKeys,
    typingDeadKeysAndCompose,
  };
  for (auto &test : tests)
    test ();
  if (failures)
    std::printf ("%d failures\n", failures);
  else
    std::printf ("all %zu tests passed\n", tests.size ());
  return failures ? 1 : 0;
}
