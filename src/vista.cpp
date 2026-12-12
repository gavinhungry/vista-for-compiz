#include "vista.h"

#include <cmath>

#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/extensions/Xrandr.h>

#include <animation/animation.h>
#include <core/atoms.h>

using namespace vista;

COMPIZ_PLUGIN_20090315 (vista, VistaPluginVTable);

namespace
{

/* Opening and closing, at full distance. */
const float DURATION = 0.250f;
/* How long the remaining windows take to settle after one closes. */
const float RELAYOUT = 0.200f;
/* How long the hover effect takes to fade fully in or out. */
const float HOVER_FADE = 0.150f;
/* How far the hovered window grows at each end of its longer side. */
const float HOVER_LIFT = 12;

/* Space around the grid, and between windows in it. */
const int PADDING = 48;
const int GAP = 24;
/* Space above the filter box, as in GNOME Shell, and between it and the
 * grid below. */
const int SEARCH_TOP = 12;
const int SEARCH_MARGIN = 24;
/* The caret's blink, on and off, as GTK's, which stops after a while
 * without typing. */
const unsigned int BLINK_MS = 600;
const float BLINK_TIMEOUT = 10;
/* Clicks closer together than this, in time and space, make a double
 * click. */
const Time MULTI_CLICK_MS = 400;
const int MULTI_CLICK_DISTANCE = 4;
/* A cancelled close doesn't send us a notification. */
const auto CLOSE_DIALOG_TIMEOUT = std::chrono::seconds (5);

/* Size of a minimized window's card when it starts animating in, relative
 * to its slot. */
const float CARD_START_SCALE = 0.3f;


/* What the filter matches a window by: its title and application names. */
WindowNames
windowNames (CompWindow *w)
{
  WindowNames names;
  names.setTitle (windowTitle (w->id ()));
  XClassHint hint;
  if (XGetClassHint (screen->dpy (), w->id (), &hint))
  {
    for (char *name : { hint.res_name, hint.res_class })
    {
      if (name)
      {
        names.addApplication (name);
        XFree (name);
      }
    }
  }
  return names;
}

/* Where a card animates in from and out to: the bottom center of the work
 * area, small. */
RectF
cardStart (const CompRect &work, const RectF &slot)
{
  float w = slot.width * CARD_START_SCALE, h = slot.height * CARD_START_SCALE;
  return RectF ((work.x1 () + work.x2 ()) / 2.0f - w / 2, work.y2 () - h, w, h);
}

/* Map screen coordinates into a preview, allowing for pixel rounding in
 * both the direct transform and the offscreen texture's destination. */
CompRect
previewRect (const RectF &slot, const CompRect &frame, const CompRect &source)
{
  float scale = slot.width / std::max (frame.width (), 1);
  return CompRect (std::floor (slot.x + (source.x () - frame.x ()) * scale) - 2,
                   std::floor (slot.y + (source.y () - frame.y ()) * scale) - 2,
                   std::ceil (source.width () * scale) + 5,
                   std::ceil (source.height () * scale) + 5);
}

}

VistaScreen::VistaScreen (CompScreen *s) :
  PluginClassHandler<VistaScreen, CompScreen> (s),
  cScreen (CompositeScreen::get (s)),
  gScreen (GLScreen::get (s)),
  grab (0),
  cursor (0),
  shown (false),
  painting (false),
  backdropStale (false),
  detail (1),
  detailFrom (1),
  openNow (0),
  highlight (None),
  pressed (None),
  pressedButton (0)
{
  ScreenInterface::setHandler (screen, false);
  CompositeScreenInterface::setHandler (cScreen, false);
  GLScreenInterface::setHandler (gScreen, false);
  int error;
  if (!XRRQueryExtension (screen->dpy (), &randrEvent, &error))
    randrEvent = -1;

  /* Holding the key down only toggles once: its repeats (which compiz
   * spots) are taken and ignored. A new press still turns the overview
   * around partway through opening or closing. */
  auto initiate = [this] (CompAction *, CompAction::State, CompOption::Vector &options) {
    if (CompOption::getBoolOptionNamed (options, "is_repeated", false))
      return true;
    return toggle ();
  };
  optionSetInitiateKeyInitiate (initiate);
  optionSetInitiateEdgeInitiate (initiate);

  auto font = [this] (CompOption *, Options) { fontChanged (); };
  optionSetFilterFontNotify (font);
  optionSetFilterFontSizeNotify (font);

  auto accent = [this] (CompOption *, Options) {
    if (shown)
      cScreen->damageRegion (searchBox.paintBounds ());
  };
  optionSetUseFilterAccentColorNotify (accent);
  optionSetAccentColorNotify (accent);

  blink.setTimes (BLINK_MS, BLINK_MS);
  blink.setCallback ([this] { return blinkCaret (); });

  /* Default matches are only compiled once settings are loaded; do it now
   * in case nothing sets this one. */
  optionGetWindowMatch ().update ();
}

VistaScreen::~VistaScreen ()
{
  releaseGrab ();
}

void
VistaScreen::releaseGrab ()
{
  if (!grab)
    return;
  XDestroyWindow (screen->dpy (), inputShield);
  inputShield = None;
  screen->removeGrab (grab, NULL);
  grab = 0;
}

/* Cover the real application windows but leave Compiz's hot edges above
 * the shield. New or raised clients can change the top of the stack. */
void
VistaScreen::stackInputShield ()
{
  if (!inputShield)
    return;
  const CompWindowList &windows = screen->windows ();
  for (auto it = windows.rbegin (); it != windows.rend (); ++it)
  {
    CompWindow *w = *it;
    if (w->destroyed () || !w->managed () || !w->isViewable ())
      continue;
    XWindowChanges changes {};
    changes.sibling = ROOTPARENT (w);
    changes.stack_mode = Above;
    XConfigureWindow (screen->dpy (), inputShield, CWSibling | CWStackMode, &changes);
    break;
  }
}

bool
VistaScreen::toggle ()
{
  if (grab)
  {
    close ();
    return true;
  }
  return open ();
}

bool
VistaScreen::open ()
{
  if (grab || screen->outputDevs ().empty () || screen->otherGrabExist ("vista", NULL))
    return false;

  cursor = screen->normalCursor ();
  grab = screen->pushGrab (cursor, "vista");
  if (!grab)
    return false;

  /* The grab redirects motion, but crossing a real frame boundary can
   * still send enter/leave events to the app beneath the overview. */
  XSetWindowAttributes attrs {};
  attrs.override_redirect = True;
  inputShield = XCreateWindow (screen->dpy (), screen->root (), 0, 0,
                               screen->width (), screen->height (), 0, 0,
                               InputOnly, CopyFromParent, CWOverrideRedirect, &attrs);
  stackInputShield ();
  /* Watch primary changes without replacing Compiz's root event mask. */
  if (randrEvent >= 0)
    XRRSelectInput (screen->dpy (), inputShield, RRScreenChangeNotifyMask | RROutputChangeNotifyMask);
  XMapWindow (screen->dpy (), inputShield);

  now = Clock::now ();
  /* Reopening while it closes carries on from where it got to. */
  if (!shown)
  {
    field.clear ();
    query.clear ();
    typing.reset ();
    layoutOutput (primaryOutput ());
    detail = detailFrom = 1;
    openNow = 0;
    openness = Fade (0);
    setShown (true);
  }
  else
  {
    /* Maps and resizes during close don't update the grid. */
    for (CompWindow *w : screen->windows ())
    {
      if (!findItem (w->id ()) && isCandidate (w))
        addWindow (w);
    }
    relayout (optionGetAnimations ());
  }

  pressed = None;
  pressedBox = SearchBox::Hit::Outside;
  dragging = false;
  lastCursor = CompPoint (pointerX, pointerY);
  hoverActive = false;
  searchHover = SearchBox::Hit::Outside;
  resetBlink ();
  closing.clear ();
  detailFrom = detail;
  openness.retarget (1, optionGetAnimations (), DURATION, now);
  cScreen->damageScreen ();
  return true;
}

void
VistaScreen::close ()
{
  if (!grab)
    return;

  releaseGrab ();

  now = Clock::now ();
  highlight = None;
  focus = Focus::Filter;
  typing.reset ();
  blink.stop ();
  caretOn = true;
  dragging = false;
  updateLifts ();
  detailFrom = detail;
  openness.retarget (0, optionGetAnimations (), DURATION, now);
  cScreen->damageScreen ();
}

/* Puts the filter box at the top of the work area, sized for its font,
 * and the grid's area below it. */
void
VistaScreen::placeSearch ()
{
  searchBox.setFont (optionGetFilterFont (), optionGetFilterFontSize ());
  int width = std::max (std::min (SearchBox::WIDTH, work.width () - 2 * PADDING), 1);
  int height = searchBox.height ();
  searchBox.place (CompRect (work.x1 () + (work.width () - width) / 2,
                             work.y1 () + SEARCH_TOP, width, height));
  area = Rect { work.x1 () + PADDING, work.y1 () + SEARCH_TOP + height + SEARCH_MARGIN,
                work.x2 () - PADDING, work.y2 () - PADDING };
}

/* The filter's font changed: while open, the box (and the grid below it,
 * if the box's height changes) follows straight away. */
void
VistaScreen::fontChanged ()
{
  if (!shown)
    return;
  now = Clock::now ();
  int top = area.top;
  placeSearch ();
  if (area.top != top)
    relayout (optionGetAnimations ());
  cScreen->damageScreen ();
}

void
VistaScreen::finishClose ()
{
  items.clear ();
  itemIndex.clear ();
  grid = {};
  gridWindows.clear ();
  setShown (false);
  cScreen->damageScreen ();
}

void
VistaScreen::setShown (bool on)
{
  shown = on;
  screen->handleEventSetEnabled (this, on);
  screen->outputChangeNotifySetEnabled (this, on);
  cScreen->preparePaintSetEnabled (this, on);
  cScreen->donePaintSetEnabled (this, on);
  gScreen->glPaintOutputSetEnabled (this, on);
  for (CompWindow *w : screen->windows ())
    VistaWindow::get (w)->setHooks (on);
}

bool
VistaScreen::isCandidate (CompWindow *w)
{
  if (w->destroyed () || w->overrideRedirect () || w->shaded ())
    return false;
  if (w->minimized () ? !optionGetIncludeMinimized () : !w->isViewable ())
    return false;
  if (w->desktop () != screen->currentDesktop () && w->desktop () != 0xffffffff)
    return false;
  if (w->state () & (CompWindowStateSkipTaskbarMask | CompWindowStateSkipPagerMask))
    return false;
  /* Dialogs that belong to another window stay with it. */
  if (w->transientFor () && screen->findWindow (w->transientFor ()))
    return false;
  if (!(w->type () & (CompWindowTypeNormalMask | CompWindowTypeDialogMask |
                      CompWindowTypeModalDialogMask)) ||
      !optionGetWindowMatch ().evaluate (w))
    return false;
  CompRect r = w->borderRect ();
  return r.width () > 0 && r.height () > 0 && r.intersects (primary);
}

/* Lays out the windows that match the filter. The rest stay where they
 * are while they fade. */
void
VistaScreen::relayout (bool animate)
{
  std::vector<Rect> frames;
  gridWindows.clear ();
  for (const Item &item : items)
  {
    if (item.matching)
    {
      frames.push_back (item.frame);
      gridWindows.push_back (item.id);
    }
  }
  grid = layout (frames, area, GAP);
  /* If the search box and margins leave no grid, keep the real frames. */
  if (grid.slots.empty () && !frames.empty ())
  {
    grid.slots = std::move (frames);
    grid.lines.emplace_back ();
    for (size_t i = 0; i < grid.slots.size (); i++)
      grid.lines.back ().push_back (i);
  }

  float t = relayoutFade.current (now);
  size_t i = 0;
  for (Item &item : items)
  {
    item.prevTo = item.to = RectF::lerp (item.prevTo, item.to, t);
    if (!item.matching)
      continue;
    item.to = RectF (grid.slots[i++]);
    if (item.card)
      item.from = cardStart (work, item.to);
    if (!animate)
      item.prevTo = item.to;
  }
  relayoutFade.restart (animate ? RELAYOUT : 0, now);
}

/* Shows only the windows matching the filter's text. */
void
VistaScreen::updateFilter (Item *changedItem)
{
  bool changed = false;
  auto update = [&] (Item &item) {
    bool match = item.names.matches (query);
    if (match == item.matching)
      return;
    item.matching = match;
    item.shown.retarget (match ? 1 : 0, optionGetAnimations (), RELAYOUT, now);
    changed = true;
  };
  if (changedItem)
    update (*changedItem);
  else
  {
    query = filterQuery (field.utf8 ());
    for (Item &item : items)
      update (item);
  }
  if (changed)
  {
    relayout (optionGetAnimations ());
    Item *selected = findItem (highlight);
    if (selected && !selected->matching)
      setHighlight (None, focus == Focus::Keyboard ? Focus::Filter : focus);
    else
      updateLifts ();
  }
  else if (changedItem && changedItem->card && changedItem->matching)
  {
    RectF r = itemRect (*changedItem);
    cScreen->damageRegion (CompRect (std::floor (r.x), std::floor (r.y),
                                     std::ceil (r.width) + 1, std::ceil (r.height) + 1));
  }
}

float
VistaScreen::itemOpacity (const Item &item) const
{
  float shown = item.shown.current (now);
  if (item.card)
    return shown * openNow;
  return std::max (shown, 1 - openNow);
}

void
VistaScreen::addWindow (CompWindow *w)
{
  CompRect r = w->borderRect ();
  Item item;
  item.id = w->id ();
  item.frame = Rect { r.x1 (), r.y1 (), r.x2 (), r.y2 () };
  item.from = item.to = item.prevTo = toRectF (r);
  item.names = windowNames (w);
  item.matching = item.names.matches (query);
  item.shown = Fade (item.matching ? 1 : 0);
  if (w->minimized ())
    item.card = std::make_shared<Card> ();
  itemIndex.emplace (item.id, items.size ());
  items.push_back (std::move (item));
}

Item *
VistaScreen::findItem (Window id)
{
  auto it = itemIndex.find (id);
  return it == itemIndex.end () ? NULL : &items[it->second];
}

RectF
VistaScreen::baseRect (const Item &item) const
{
  RectF slot = RectF::lerp (item.prevTo, item.to, relayoutFade.current (now));
  return RectF::lerp (item.from, slot, openNow);
}

RectF
VistaScreen::itemRect (const Item &item) const
{
  return baseRect (item).grown (HOVER_LIFT * item.lift.current (now));
}

Item *
VistaScreen::itemAt (int x, int y)
{
  for (auto it = items.rbegin (); it != items.rend (); ++it)
  {
    if (it->matching && itemRect (*it).contains (x, y))
      return &*it;
  }
  return NULL;
}

/* A text cursor over the filter box's text (and while selecting it), a
 * pointing hand over a window or card, wherever it is right now, and an
 * arrow elsewhere. */
void
VistaScreen::updateCursor ()
{
  if (!grab)
    return;
  SearchBox::Hit hit = dragging ? SearchBox::Hit::Text
                                : searchBox.hit (pointerX, pointerY, field);
  Cursor want;
  if (hit == SearchBox::Hit::Text)
    want = screen->cursorCache (XC_xterm);
  else if (hit == SearchBox::Hit::Outside && itemAt (pointerX, pointerY))
    want = screen->cursorCache (XC_hand2);
  else
    want = screen->normalCursor ();
  if (want && want != cursor)
  {
    cursor = want;
    screen->updateGrab (grab, cursor);
  }
}

void
VistaScreen::setHover (Item *item)
{
  /* After keyboard navigation, blank space clears the zoom without
   * sending the caret back to the filter. */
  setHighlight (item ? item->id : None, focus == Focus::Filter ? Focus::Filter : Focus::Mouse);
}

void
VistaScreen::setHighlight (Window id, Focus next)
{
  if (id == highlight && focus == next)
    return;
  bool wasEditing = focus == Focus::Filter;
  focus = next;
  highlight = id;
  if (!wasEditing && focus == Focus::Filter)
    resetBlink ();
  else if (wasEditing && focus != Focus::Filter)
    blink.stop ();
  updateLifts ();
}

/* Shows the caret and starts its blink again, as after typing. */
void
VistaScreen::resetBlink ()
{
  caretOn = true;
  blinkStart = Clock::now ();
  blink.stop ();
  auto [start, end] = field.selection ();
  if (grab && focus == Focus::Filter && start == end)
    blink.start ();
  cScreen->damageRegion (searchBox.rect ());
}

bool
VistaScreen::blinkCaret ()
{
  float idle = std::chrono::duration<float> (Clock::now () - blinkStart).count ();
  bool on = caretOn;
  bool blinking = grab && focus == Focus::Filter && idle < BLINK_TIMEOUT;
  caretOn = blinking ? !caretOn : true;
  if (caretOn != on)
    cScreen->damageRegion (searchBox.rect ());
  return blinking;
}

/* A press in the filter box focuses it. In the text, it puts the caret
 * there (Shift extends the selection) and starts selecting by dragging; a
 * double click selects a word, and a triple click all of it. */
void
VistaScreen::pressBox (const XButtonEvent &event, SearchBox::Hit hit)
{
  setHighlight (None, Focus::Filter);
  typing.reset ();
  if (hit != SearchBox::Hit::Text)
    return;

  bool again = event.time - lastClick < MULTI_CLICK_MS &&
               std::abs (event.x_root - lastClickX) <= MULTI_CLICK_DISTANCE &&
               std::abs (event.y_root - lastClickY) <= MULTI_CLICK_DISTANCE;
  clicks = again ? clicks % 3 + 1 : 1;
  lastClick = event.time;
  lastClickX = event.x_root;
  lastClickY = event.y_root;

  size_t pos = searchBox.positionAt (field, event.x_root);
  if (clicks == 2)
    field.selectWordAt (pos);
  else if (clicks == 3)
    field.selectAll ();
  else
  {
    field.setCaret (pos, event.state & ShiftMask);
    dragging = true;
    hoverActive = false;
  }
  resetBlink ();
}

/* The lifted window is also where the next navigation key starts. */
void
VistaScreen::updateLifts ()
{
  for (Item &it : items)
    it.lift.retarget (it.id == highlight ? 1 : 0, optionGetAnimations (), HOVER_FADE, now);
  cScreen->damageScreen ();
}

namespace
{

int
indexOf (const std::vector<Window> &which, Window id)
{
  for (size_t i = 0; i < which.size (); i++)
  {
    if (which[i] == id)
      return i;
  }
  return -1;
}

}

/* Down enters the grid near its center. Up from the top of a column
 * or the first row returns to the filter box. */
void
VistaScreen::moveHighlight (Direction direction)
{
  int from = indexOf (gridWindows, highlight);
  int next;
  if (from < 0)
  {
    if (direction == Direction::Up)
      setHighlight (None, Focus::Filter);
    if (direction != Direction::Down)
      return;
    next = entryPoint (grid, (area.left + area.right) / 2.0f);
    if (next < 0)
      return;
  }
  else
  {
    next = neighbor (grid, from, direction);
    if (next < 0 && direction != Direction::Up)
      next = from;
  }
  if (next < 0)
    setHighlight (None, Focus::Filter);
  else
    setHighlight (gridWindows[next], Focus::Keyboard);
}

/* Tab and Shift+Tab: the next or previous window in layout order, wrapping;
 * with no highlight, the first or last. */
void
VistaScreen::cycleHighlight (bool backwards)
{
  std::vector<int> order = layoutOrder (grid);
  if (order.empty ())
    return;
  int n = order.size ();
  auto pos = std::find (order.begin (), order.end (), indexOf (gridWindows, highlight));
  int next;
  if (pos == order.end ())
    next = backwards ? order.back () : order.front ();
  else
    next = order[((pos - order.begin ()) + (backwards ? n - 1 : 1)) % n];
  setHighlight (gridWindows[next], Focus::Keyboard);
}

/* Keys for the filter box while it has focus: moving the caret, and
 * deleting. */
bool
VistaScreen::editKey (KeySym sym, bool ctrl, bool shift)
{
  switch (sym)
  {
    case XK_Home:
    case XK_KP_Home:
      field.moveCaret (Field::Motion::Home, shift);
      break;
    case XK_End:
    case XK_KP_End:
      field.moveCaret (Field::Motion::End, shift);
      break;
    case XK_BackSpace:
      field.backspace (ctrl);
      updateFilter ();
      return true;
    case XK_Delete:
    case XK_KP_Delete:
      field.del (ctrl);
      updateFilter ();
      return true;
    case XK_a:
      if (!ctrl)
        return false;
      field.selectAll ();
      break;
    default:
      return false;
  }
  /* The key handler resets the blink and repaints the box. */
  return true;
}

bool
VistaScreen::handleKey (XKeyEvent &event)
{
  KeySym sym = XkbKeycodeToKeysym (screen->dpy (), event.keycode, 0, 0);
  KeySym typed;
  XLookupString (&event, NULL, 0, &typed, NULL);
  /* Num Lock and Shift decide whether keypad keys type or navigate. */
  if (IsKeypadKey (sym))
    sym = typed;
  bool ctrl = event.state & ControlMask;
  bool shift = event.state & ShiftMask;
  bool editing = focus == Focus::Filter;

  switch (sym)
  {
    /* From the box, clears it first. */
    case XK_Escape:
      typing.reset ();
      if (editing && !field.empty ())
      {
        field.clear ();
        updateFilter ();
      }
      else
        close ();
      return true;

    /* Switches to the selected window, or selects the first. */
    case XK_Return:
    case XK_KP_Enter:
    {
      typing.reset ();
      if (Item *item = findItem (highlight))
        activate (*item);
      else
        cycleHighlight (false);
      return true;
    }

    case XK_Left:
    case XK_KP_Left:
    case XK_Right:
    case XK_KP_Right:
    {
      bool left = sym == XK_Left || sym == XK_KP_Left;
      if (editing && !field.empty ())
      {
        typing.reset ();
        if (left)
          field.moveCaret (ctrl ? Field::Motion::WordLeft : Field::Motion::Left, shift);
        else
          field.moveCaret (ctrl ? Field::Motion::WordRight : Field::Motion::Right, shift);
      }
      else
        moveHighlight (left ? Direction::Left : Direction::Right);
      return true;
    }
    case XK_Up:
    case XK_KP_Up:
      moveHighlight (Direction::Up);
      return true;
    case XK_Down:
    case XK_KP_Down:
      moveHighlight (Direction::Down);
      return true;

    case XK_Tab:
    case XK_ISO_Left_Tab:
      cycleHighlight (shift);
      return true;
  }

  if (editing && editKey (sym, ctrl, shift))
  {
    typing.reset ();
    return true;
  }

  /* Shortcuts aren't typing: the overview's own binding, for one, needs to
   * reach compiz. */
  if (event.state & (ControlMask | Mod1Mask | Mod4Mask))
    return false;
  Typing::Result result = typing.feed (typed);
  if (!result.typed)
    return false;
  if (result.text.empty ())
    return true;

  /* Typing outside the filter returns to it; `/` only does that. */
  if (!editing)
  {
    setHighlight (None, Focus::Filter);
    if (result.text == "/")
      return true;
  }
  field.insert (result.text);
  updateFilter ();
  return true;
}

void
VistaScreen::activate (Item &item)
{
  CompWindow *w = screen->findWindow (item.id);
  close ();
  if (!w)
    return;
  if (w->minimized ())
  {
    w->unminimize ();
    /* It eases back from its card's slot, rather than in the animation
     * plugin's unminimize effect. */
    if (CompPlugin::find ("animation"))
    {
      AnimWindow *aw = AnimWindow::get (w);
      if (aw && aw->curAnimation ())
        aw->postAnimationCleanUp ();
    }
  }
  w->activate ();
}

void
VistaScreen::windowGone (CompWindow *w)
{
  closing.erase (w->id ());
  auto it = itemIndex.find (w->id ());
  if (it == itemIndex.end ())
    return;

  now = Clock::now ();
  size_t pos = it->second;
  itemIndex.erase (it);
  items.erase (items.begin () + pos);
  for (size_t i = pos; i < items.size (); i++)
    itemIndex[items[i].id] = i;
  if (highlight == w->id ())
    setHighlight (None, focus == Focus::Keyboard ? Focus::Filter : focus);
  if (grab)
    relayout (optionGetAnimations ());
  cScreen->damageScreen ();
}

/* Keep the slot and filter state through minimize, hide and unmap. */
void
VistaScreen::windowMinimized (CompWindow *w)
{
  if (!optionGetIncludeMinimized ())
  {
    windowGone (w);
    return;
  }
  Item *item = findItem (w->id ());
  if (!item || item->card)
    return;
  item->card = std::make_shared<Card> ();
  item->from = cardStart (work, item->to);
  cScreen->damageScreen ();
}

/* A minimized window was restored: it's shown as itself from now on, and
 * returns from its slot to where it really is. */
void
VistaScreen::windowRestored (CompWindow *w)
{
  Item *item = findItem (w->id ());
  if (!item || !item->card)
    return;
  item->card.reset ();
  CompRect r = w->borderRect ();
  windowMoved (w, item->frame.width () != r.width () || item->frame.height () != r.height ());
}

/* A window appeared. If it belongs to one asked to close (a "save
 * changes?" dialog, say), the overview gives way to it. Otherwise, if it
 * would have been in the overview, it eases into a new layout from where
 * it is. */
void
VistaScreen::windowMapped (CompWindow *w)
{
  if (!grab || findItem (w->id ()))
    return;

  now = Clock::now ();
  bool dialog = w->type () & (CompWindowTypeDialogMask | CompWindowTypeModalDialogMask);
  bool groupDialog = dialog && (!w->transientFor () || w->transientFor () == screen->root ());
  for (auto it = closing.begin (); it != closing.end ();)
  {
    if (it->second <= now)
    {
      it = closing.erase (it);
      continue;
    }
    Window id = it->first;
    CompWindow *owner = screen->findWindow (id);
    if (w->transientFor () == id ||
        (groupDialog && owner && w->clientLeader () && w->clientLeader () == owner->clientLeader ()))
    {
      close ();
      w->activate ();
      return;
    }
    ++it;
  }

  if (!isCandidate (w))
    return;
  addWindow (w);
  relayout (optionGetAnimations ());
  cScreen->damageScreen ();
}

/* A window moved or changed size: it returns to where it is now, and a new
 * size needs a new layout. */
void
VistaScreen::windowMoved (CompWindow *w, bool resized)
{
  Item *item = findItem (w->id ());
  if (!item || item->card)
    return;
  CompRect r = w->borderRect ();
  item->frame = Rect { r.x1 (), r.y1 (), r.x2 (), r.y2 () };
  item->from = toRectF (r);
  if (resized && grab)
  {
    now = Clock::now ();
    relayout (optionGetAnimations ());
  }
  cScreen->damageScreen ();
}

void
VistaScreen::handleEvent (XEvent *event)
{
  if (grab)
  {
    switch (event->type)
    {
      case KeyPress:
        if (event->xkey.root == screen->root ())
        {
          now = Clock::now ();
          if (handleKey (event->xkey))
          {
            /* Keyboard input takes over until the pointer moves again. */
            hoverActive = false;
            if (focus == Focus::Filter)
            {
              setHighlight (None, Focus::Filter);
              resetBlink ();
            }
            return;
          }
        }
        break;

      case ButtonPress:
        if (event->xbutton.root == screen->root ())
        {
          /* A wheel event or second button must not steal the release
           * that ends a text selection. */
          if (dragging)
            return;
          now = Clock::now ();
          pressedButton = event->xbutton.button;
          pressedBox = searchBox.hit (event->xbutton.x_root, event->xbutton.y_root, field);
          if (pressedBox != SearchBox::Hit::Outside)
          {
            if (pressedButton == Button1)
              pressBox (event->xbutton, pressedBox);
            return;
          }
          Item *item = itemAt (event->xbutton.x_root, event->xbutton.y_root);
          pressed = item ? item->id : None;
          return;
        }
        break;

      case ButtonRelease:
        if (event->xbutton.root == screen->root () &&
            event->xbutton.button == pressedButton)
        {
          now = Clock::now ();
          pressedButton = 0;
          /* The box never closes the overview; its clear button clears
           * it. */
          if (pressedBox != SearchBox::Hit::Outside)
          {
            if (pressedBox == SearchBox::Hit::Clear && event->xbutton.button == Button1 &&
                searchBox.hit (event->xbutton.x_root, event->xbutton.y_root, field) ==
                  SearchBox::Hit::Clear)
            {
              field.clear ();
              updateFilter ();
              resetBlink ();
            }
            pressedBox = SearchBox::Hit::Outside;
            dragging = false;
            updateCursor ();
            return;
          }
          Item *item = itemAt (event->xbutton.x_root, event->xbutton.y_root);
          Window id = item ? item->id : None;
          if (id != pressed)
            return;
          if (event->xbutton.button > Button3)
            return;
          if (!item || event->xbutton.button == Button3)
            close ();
          else if (event->xbutton.button == Button1)
            activate (*item);
          else if (event->xbutton.button == Button2)
          {
            if (CompWindow *w = screen->findWindow (id))
            {
              closing[id] = now + CLOSE_DIALOG_TIMEOUT;
              w->close (screen->getCurrentTime ());
            }
          }
          return;
        }
        break;

      case PropertyNotify:
        if (event->xproperty.window == screen->root () && event->xproperty.atom == Atoms::workarea)
        {
          outputChanged = true;
          cScreen->damageScreen ();
        }
        else if (event->xproperty.atom == Atoms::wmIcon)
        {
          Item *item = findItem (event->xproperty.window);
          if (item && item->card)
          {
            item->card->invalidate ();
            if (item->matching)
              cScreen->damageScreen ();
          }
        }
        else if (event->xproperty.atom == XA_WM_NAME || event->xproperty.atom == Atoms::wmName ||
            event->xproperty.atom == XA_WM_CLASS)
        {
          if (Item *item = findItem (event->xproperty.window))
          {
            now = Clock::now ();
            if (CompWindow *w = screen->findWindow (item->id))
            {
              if (event->xproperty.atom == XA_WM_CLASS)
                item->names = windowNames (w);
              else
                item->names.setTitle (windowTitle (item->id));
              if (item->card)
                item->card->invalidate ();
              updateFilter (item);
            }
          }
        }
        break;

      case MotionNotify:
        if (event->xmotion.root == screen->root ())
        {
          CompPoint pos (event->xmotion.x_root, event->xmotion.y_root);
          if (pos == lastCursor)
            break;
          lastCursor = pos;
          now = Clock::now ();
          if (dragging)
          {
            field.setCaret (searchBox.positionAt (field, event->xmotion.x_root), true);
            resetBlink ();
          }
          SearchBox::Hit hover = searchBox.hit (event->xmotion.x_root, event->xmotion.y_root, field);
          if (hover != searchHover)
          {
            searchHover = hover;
            cScreen->damageRegion (searchBox.rect ());
          }
          updateCursor ();
          /* Only once fully open and still. */
          if (!dragging && openness.done (now) && openness.target () == 1)
          {
            hoverActive = true;
            setHover (itemAt (event->xmotion.x_root, event->xmotion.y_root));
          }
        }
        break;
    }
  }

  if (randrEvent >= 0 && (event->type == randrEvent + RRScreenChangeNotify ||
                          event->type == randrEvent + RRNotify))
  {
    outputChanged = true;
    cScreen->damageScreen ();
  }
  screen->handleEvent (event);
}

void
VistaScreen::outputChangeNotify ()
{
  screen->outputChangeNotify ();
  outputChanged = true;
  cScreen->damageScreen ();
}

/* Rebuild from current frames, keeping the filter across monitor changes. */
void
VistaScreen::layoutOutput (const CompOutput &output)
{
  outputChanged = false;
  primary = output;
  work = output.workArea () & output;
  placeSearch ();
  backdropStale = true;
  items.clear ();
  itemIndex.clear ();
  for (CompWindow *w : screen->windows ())
  {
    if (isCandidate (w))
      addWindow (w);
  }
  relayout (false);
  highlight = None;
  focus = Focus::Filter;
  hoverActive = false;
  searchHover = SearchBox::Hit::Outside;
}

void
VistaScreen::preparePaint (int ms)
{
  now = Clock::now ();
  /* Wait until Compiz has processed the output and work area changes. */
  if (outputChanged && grab)
  {
    outputChanged = false;
    if (screen->outputDevs ().empty ())
      close ();
    else
    {
      XResizeWindow (screen->dpy (), inputShield, screen->width (), screen->height ());
      const CompOutput &output = primaryOutput ();
      if (primary != output || work != (output.workArea () & output))
      {
        layoutOutput (output);
        resetBlink ();
      }
    }
  }
  openNow = openness.current (now);
  detail = detailAlpha (detailFrom, openness, now);
  cScreen->preparePaint (ms);
}

void
VistaScreen::donePaint ()
{
  bool moving = !openness.done (now) || !relayoutFade.done (now);
  for (const Item &item : items)
    moving |= !item.lift.done (now) || !item.shown.done (now);

  /* Follow relayouts under a stationary pointer only after a real move. */
  updateCursor ();
  if (grab && hoverActive && relayoutFade.done (now))
    setHover (itemAt (pointerX, pointerY));

  if (moving)
    cScreen->damageScreen ();
  else if (!grab && openness.target () == 0)
    finishClose ();

  cScreen->donePaint ();
}

bool
VistaScreen::glPaintOutput (const GLScreenPaintAttrib &attrib,
                            const GLMatrix &transform, const CompRegion &region,
                            CompOutput *output, unsigned int mask)
{
  /* Compiz can request an empty region on an unaffected output. */
  bool full = mask & PAINT_SCREEN_FULL_MASK;
  if (!full && region.isEmpty ())
    return gScreen->glPaintOutput (attrib, transform, region, output, mask);

  /* Let Compiz retry with a full output rather than replay the overlay
   * for every fragment of a heavily damaged region. */
  if (!full && region.numRects () > 16 && output->intersects (primary))
    return false;

  if (backdropStale)
  {
    backdrop.update (primary);
    backdropStale = false;
  }

  mask |= PAINT_SCREEN_WITH_TRANSFORMED_WINDOWS_MASK;
  if (!gScreen->glPaintOutput (attrib, transform, region, output, mask))
    return false;

  GLMatrix sTransform (transform);
  sTransform.toScreenSpace (output, -DEFAULT_Z_CAMERA);

  if (full || region.contains (*output))
    paintOverview (sTransform, *output);
  else
  {
    /* Transformed windows ignore their paint region. Clip the overlay
     * explicitly so translucent edges aren't blended over old pixels. */
    GLboolean scissor = glIsEnabled (GL_SCISSOR_TEST);
    GLint box[4];
    glGetIntegerv (GL_SCISSOR_BOX, box);
    glEnable (GL_SCISSOR_TEST);
    for (CompRect clip : region.rects ())
    {
      if (scissor)
        clip = clip & CompRect (box[0], screen->height () - box[1] - box[3], box[2], box[3]);
      if (clip.isEmpty ())
        continue;
      glScissor (clip.x (), screen->height () - clip.y2 (), clip.width (), clip.height ());
      paintOverview (sTransform, clip);
    }
    glScissor (box[0], box[1], box[2], box[3]);
    if (!scissor)
      glDisable (GL_SCISSOR_TEST);
  }
  return true;
}

void
VistaScreen::paintOverview (const GLMatrix &sTransform, const CompRect &clip)
{
  if (clip.intersects (primary))
    backdrop.draw (sTransform, primary, openNow);

  for (Item &item : items)
  {
    if (!item.card || !itemOpacity (item))
      continue;
    RectF r = itemRect (item);
    if (r.x >= clip.x2 () || r.y >= clip.y2 () ||
        r.x + r.width <= clip.x1 () || r.y + r.height <= clip.y1 ())
      continue;
    CompWindow *w = screen->findWindow (item.id);
    if (!w)
      continue;
    item.card->render (w, item.names.title (), std::round (item.to.width),
                       std::round (item.to.height));
    item.card->draw (sTransform, r, baseRect (item), itemOpacity (item));
  }

  painting = true;
  for (CompWindow *w : cScreen->getWindowPaintList ())
  {
    if (w->destroyed () || !w->isViewable ())
      continue;
    Item *item = findItem (w->id ());
    if (item && !item->card && itemOpacity (*item) &&
        clip.intersects (previewRect (itemRect (*item), w->borderRect (), w->outputRect ())))
    {
      GLWindow *gw = GLWindow::get (w);
      gw->glPaint (gw->paintAttrib (), sTransform, CompRegion::infinite (), 0);
    }
  }
  painting = false;

  /* Over the windows, which can pass under it while they move. */
  if (clip.intersects (searchBox.paintBounds ()))
  {
    searchBox.update (field, focus == Focus::Filter, caretOn, searchHover,
                      optionGetUseFilterAccentColor (), optionGetAccentColor ());
    searchBox.draw (sTransform, openNow);
  }
}

const Offscreen::Behind *
VistaScreen::behind () const
{
  GLuint texture = backdrop.texture ();
  if (!texture || !CompPlugin::find ("blur"))
    return NULL;
  behindInfo = Offscreen::Behind { texture, primary };
  return &behindInfo;
}

const CompOutput &
VistaScreen::primaryOutput () const
{
  const CompOutput::vector &outputs = screen->outputDevs ();
  Display *dpy = screen->dpy ();
  if (randrEvent >= 0)
  {
    RROutput primary = XRRGetOutputPrimary (dpy, screen->root ());
    XRRScreenResources *res = primary ? XRRGetScreenResourcesCurrent (dpy, screen->root ()) : NULL;
    XRROutputInfo *info = res ? XRRGetOutputInfo (dpy, res, primary) : NULL;
    XRRCrtcInfo *crtc = info && info->crtc ? XRRGetCrtcInfo (dpy, res, info->crtc) : NULL;

    const CompOutput *match = NULL;
    if (crtc)
    {
      CompRect rect (crtc->x, crtc->y, crtc->width, crtc->height);
      for (const CompOutput &output : outputs)
      {
        if (output == rect)
        {
          match = &output;
          break;
        }
      }
      XRRFreeCrtcInfo (crtc);
    }
    if (info)
      XRRFreeOutputInfo (info);
    if (res)
      XRRFreeScreenResources (res);
    if (match)
      return *match;
  }

  return outputs.front ();
}

VistaWindow::VistaWindow (CompWindow *w) :
  PluginClassHandler<VistaWindow, CompWindow> (w),
  window (w),
  cWindow (CompositeWindow::get (w)),
  gWindow (GLWindow::get (w)),
  stale (true)
{
  WindowInterface::setHandler (window, false);
  CompositeWindowInterface::setHandler (cWindow, false);
  GLWindowInterface::setHandler (gWindow, false);
  if (VistaScreen::get (screen)->visible ())
    setHooks (true);
}

VistaWindow::~VistaWindow ()
{
  VistaScreen::get (screen)->windowGone (window);
}

void
VistaWindow::setHooks (bool on)
{
  gWindow->glPaintSetEnabled (this, on);
  cWindow->damageRectSetEnabled (this, on);
  if (!on)
    offscreen.release ();
  stale = true;
  window->windowNotifySetEnabled (this, on);
  window->resizeNotifySetEnabled (this, on);
  window->moveNotifySetEnabled (this, on);
}

bool
VistaWindow::glPaint (const GLWindowPaintAttrib &attrib, const GLMatrix &transform,
                      const CompRegion &region, unsigned int mask)
{
  VistaScreen *vs = VistaScreen::get (screen);
  const Item *item = vs->findItem (window->id ());

  if (item)
  {
    /* Drawn by VistaScreen::glPaintOutput, above everything else. */
    if (!vs->paintingItems () || item->card)
      return gWindow->glPaint (attrib, transform, region, mask | PAINT_WINDOW_NO_CORE_INSTANCE_MASK);

    GLWindowPaintAttrib faded (attrib);
    faded.opacity = attrib.opacity * vs->itemOpacity (*item);
    if (!faded.opacity)
      return true;

    RectF r = vs->itemRect (*item);
    CompRect frame = window->borderRect ();
    float scale = r.width / std::max (frame.width (), 1);

    /* Always enlarge the frame and content together so hover zoom can't
     * open a seam between them. Smooth scaling controls reductions only. */
    if (scale > 1.0f || (scale < 1.0f && vs->optionGetSmoothScaling ()))
    {
      CompRect capture = Offscreen::captureRect (window);
      CompRect dest (std::round (r.x + (capture.x () - frame.x ()) * scale),
                     std::round (r.y + (capture.y () - frame.y ()) * scale),
                     std::round (capture.width () * scale),
                     std::round (capture.height () * scale));
      bool drawn = offscreen.paint (window, stale, transform, dest,
                                    (float) faded.opacity / OPAQUE, vs->behind ());
      stale = false;
      if (drawn)
        return true;
    }

    GLMatrix wTransform (transform);
    /* On whole pixels, so edges (between the window and its decorations
     * too) don't straddle two. */
    wTransform.translate (std::round (r.x), std::round (r.y), 0);
    wTransform.scale (scale, scale, 1);
    wTransform.translate (-frame.x (), -frame.y (), 0);
    return gWindow->glPaint (faded, wTransform, region, mask | PAINT_WINDOW_TRANSFORMED_MASK);
  }

  /* Desktop windows stay: compiz paints no background where they are, so
   * without them nothing would clear what earlier frames left there, under
   * the backdrop while it fades. */
  if (window->outputRect ().intersects (vs->primaryRect ()) &&
      !(window->type () & CompWindowTypeDesktopMask))
  {
    GLWindowPaintAttrib faded (attrib);
    faded.opacity = faded.opacity * vs->detailOpacity ();
    if (faded.opacity == 0)
      mask |= PAINT_WINDOW_NO_CORE_INSTANCE_MASK;
    return gWindow->glPaint (faded, transform, region, mask);
  }

  return gWindow->glPaint (attrib, transform, region, mask);
}

bool
VistaWindow::damageRect (bool initial, const CompRect &rect)
{
  stale = true;
  bool handled = cWindow->damageRect (initial, rect);
  VistaScreen *vs = VistaScreen::get (screen);
  Item *item = vs->findItem (window->id ());
  if (!item || item->card)
    return handled;

  /* Moving frames already request full damage. Otherwise the preview
   * replaces this window, so its original position needs no repaint. */
  if (!(vs->cScreen->damageMask () & COMPOSITE_SCREEN_DAMAGE_ALL_MASK) &&
      vs->itemOpacity (*item))
  {
    /* Compiz reports damage relative to the inside of the X border.
     * The first capture also needs the decoration and shadow. */
    const CompWindow::Geometry &g = window->geometry ();
    CompRect source = initial ? window->outputRect () :
      CompRect (g.x () + g.border () + rect.x (), g.y () + g.border () + rect.y (),
                rect.width (), rect.height ());
    vs->cScreen->damageRegion (previewRect (vs->itemRect (*item), window->borderRect (), source));
  }
  return true;
}

void
VistaWindow::windowNotify (CompWindowNotify n)
{
  switch (n)
  {
    case CompWindowNotifyUnmap:
    case CompWindowNotifyHide:
      if (!window->minimized ())
      {
        VistaScreen::get (screen)->windowGone (window);
        break;
      }
      [[fallthrough]];
    case CompWindowNotifyMinimize:
      offscreen.release ();
      VistaScreen::get (screen)->windowMinimized (window);
      break;
    case CompWindowNotifyBeforeDestroy:
      VistaScreen::get (screen)->windowGone (window);
      break;
    case CompWindowNotifyUnminimize:
      VistaScreen::get (screen)->windowRestored (window);
      break;
    case CompWindowNotifyMap:
      VistaScreen::get (screen)->windowMapped (window);
      [[fallthrough]];
    case CompWindowNotifyRestack:
      if (window->managed ())
        VistaScreen::get (screen)->stackInputShield ();
      break;
    default:
      break;
  }
  window->windowNotify (n);
}

void
VistaWindow::resizeNotify (int dx, int dy, int dwidth, int dheight)
{
  window->resizeNotify (dx, dy, dwidth, dheight);
  VistaScreen::get (screen)->windowMoved (window, true);
}

void
VistaWindow::moveNotify (int dx, int dy, bool immediate)
{
  window->moveNotify (dx, dy, immediate);
  VistaScreen::get (screen)->windowMoved (window, false);
}

bool
VistaPluginVTable::init ()
{
  return CompPlugin::checkPluginABI ("core", CORE_ABIVERSION) &&
         CompPlugin::checkPluginABI ("composite", COMPIZ_COMPOSITE_ABI) &&
         CompPlugin::checkPluginABI ("opengl", COMPIZ_OPENGL_ABI);
}
