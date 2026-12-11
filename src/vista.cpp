#include "vista.h"

#include <X11/XKBlib.h>
#include <X11/extensions/Xrandr.h>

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
/* The band at the top kept for the search box: its margins and height. */
const int SEARCH_MARGIN = 24;
const int SEARCH_HEIGHT = 40;

void
fillRect (const GLMatrix &transform, const RectF &r, float red, float green,
          float blue, float alpha)
{
  GLVertexBuffer *stream = GLVertexBuffer::streamingBuffer ();
  GLfloat vertices[] = {
    r.x, r.y, 0,
    r.x, r.y + r.height, 0,
    r.x + r.width, r.y, 0,
    r.x + r.width, r.y + r.height, 0,
  };
  /* Premultiplied, as compiz blends. */
  GLushort color[] = {
    (GLushort) (red * alpha * 0xffff), (GLushort) (green * alpha * 0xffff),
    (GLushort) (blue * alpha * 0xffff), (GLushort) (alpha * 0xffff),
  };

  glEnable (GL_BLEND);
  stream->begin (GL_TRIANGLE_STRIP);
  stream->addColors (1, color);
  stream->addVertices (4, vertices);
  if (stream->end ())
    stream->render (transform);
  glDisable (GL_BLEND);
}

}

VistaScreen::VistaScreen (CompScreen *s) :
  PluginClassHandler<VistaScreen, CompScreen> (s),
  cScreen (CompositeScreen::get (s)),
  gScreen (GLScreen::get (s)),
  grab (0),
  shown (false),
  painting (false),
  detail (1),
  detailFrom (1),
  openNow (0),
  hovered (None),
  pressed (None),
  pressedButton (0),
  inDamage (false)
{
  ScreenInterface::setHandler (screen, false);
  CompositeScreenInterface::setHandler (cScreen, false);
  GLScreenInterface::setHandler (gScreen, false);

  auto initiate = [this] (CompAction *, CompAction::State, CompOption::Vector &) {
    return toggle ();
  };
  optionSetInitiateKeyInitiate (initiate);
  optionSetInitiateEdgeInitiate (initiate);

  /* Default matches are only compiled once settings are loaded; do it now
   * in case nothing sets this one. */
  optionGetWindowMatch ().update ();
}

VistaScreen::~VistaScreen ()
{
  if (grab)
    screen->removeGrab (grab, NULL);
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
  if (grab || screen->otherGrabExist ("vista", NULL))
    return false;

  grab = screen->pushGrab (screen->normalCursor (), "vista");
  if (!grab)
    return false;

  now = Clock::now ();
  /* Reopening while it closes carries on from where it got to. */
  if (!shown)
  {
    const CompOutput &output = primaryOutput ();
    primary = output;
    CompRect work = output.workArea () & output;
    area = Rect { work.x1 () + PADDING,
                  work.y1 () + SEARCH_MARGIN + SEARCH_HEIGHT + SEARCH_MARGIN,
                  work.x2 () - PADDING, work.y2 () - PADDING };

    items.clear ();
    for (CompWindow *w : screen->windows ())
    {
      if (!isCandidate (w))
        continue;
      CompRect r = w->borderRect ();
      Item item;
      item.id = w->id ();
      item.frame = Rect { r.x1 (), r.y1 (), r.x2 (), r.y2 () };
      item.from = RectF (r);
      items.push_back (item);
    }
    relayout (false);
    hovered = None;
    detail = detailFrom = 1;
    openNow = 0;
    openness = Fade (0);
    setShown (true);
  }

  pressed = None;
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

  screen->removeGrab (grab, NULL);
  grab = 0;

  now = Clock::now ();
  setHover (NULL);
  detailFrom = detail;
  openness.retarget (0, optionGetAnimations (), DURATION, now);
  cScreen->damageScreen ();
}

void
VistaScreen::finishClose ()
{
  items.clear ();
  setShown (false);
  cScreen->damageScreen ();
}

void
VistaScreen::setShown (bool on)
{
  shown = on;
  screen->handleEventSetEnabled (this, on);
  cScreen->preparePaintSetEnabled (this, on);
  cScreen->donePaintSetEnabled (this, on);
  cScreen->damageRegionSetEnabled (this, on);
  gScreen->glPaintOutputSetEnabled (this, on);
  for (CompWindow *w : screen->windows ())
    VistaWindow::get (w)->setHooks (on);
}

bool
VistaScreen::isCandidate (CompWindow *w)
{
  if (w->destroyed () || w->overrideRedirect () || !w->isViewable () || w->shaded ())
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

void
VistaScreen::relayout (bool animate)
{
  std::vector<Rect> frames;
  for (const Item &item : items)
    frames.push_back (item.frame);
  std::vector<Rect> slots = layout (frames, area, GAP);

  float t = relayoutFade.current (now);
  for (size_t i = 0; i < items.size (); i++)
  {
    Item &item = items[i];
    RectF to (slots[i]);
    item.prevTo = animate ? RectF::lerp (item.prevTo, item.to, t) : to;
    item.to = to;
  }
  relayoutFade.restart (animate ? RELAYOUT : 0, now);
}

Item *
VistaScreen::findItem (Window id)
{
  for (Item &item : items)
  {
    if (item.id == id)
      return &item;
  }
  return NULL;
}

RectF
VistaScreen::itemRect (const Item &item) const
{
  RectF slot = RectF::lerp (item.prevTo, item.to, relayoutFade.current (now));
  return RectF::lerp (item.from, slot, openNow).grown (HOVER_LIFT * item.lift.current (now));
}

Item *
VistaScreen::itemAt (int x, int y)
{
  for (auto it = items.rbegin (); it != items.rend (); ++it)
  {
    if (itemRect (*it).contains (x, y))
      return &*it;
  }
  return NULL;
}

void
VistaScreen::setHover (Item *item)
{
  Window id = item ? item->id : None;
  if (id == hovered)
    return;
  hovered = id;
  for (Item &it : items)
    it.lift.retarget (it.id == id ? 1 : 0, optionGetAnimations (), HOVER_FADE, now);
  cScreen->damageScreen ();
}

void
VistaScreen::activate (Item &item)
{
  CompWindow *w = screen->findWindow (item.id);
  close ();
  if (w)
    w->activate ();
}

void
VistaScreen::windowGone (CompWindow *w)
{
  auto it = std::find_if (items.begin (), items.end (),
                          [w] (const Item &item) { return item.id == w->id (); });
  if (it == items.end ())
    return;

  now = Clock::now ();
  if (hovered == w->id ())
    hovered = None;
  items.erase (it);
  if (grab)
    relayout (optionGetAnimations ());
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
          KeySym sym = XkbKeycodeToKeysym (screen->dpy (), event->xkey.keycode, 0, 0);
          if (sym == XK_Escape)
          {
            close ();
            return;
          }
        }
        break;

      case ButtonPress:
        if (event->xbutton.root == screen->root ())
        {
          now = Clock::now ();
          Item *item = itemAt (event->xbutton.x_root, event->xbutton.y_root);
          pressed = item ? item->id : None;
          pressedButton = event->xbutton.button;
          return;
        }
        break;

      case ButtonRelease:
        if (event->xbutton.root == screen->root () &&
            event->xbutton.button == pressedButton)
        {
          now = Clock::now ();
          Item *item = itemAt (event->xbutton.x_root, event->xbutton.y_root);
          Window id = item ? item->id : None;
          pressedButton = 0;
          if (id != pressed)
            return;
          if (!item || event->xbutton.button == Button3)
            close ();
          else if (event->xbutton.button == Button1)
            activate (*item);
          else if (event->xbutton.button == Button2)
          {
            if (CompWindow *w = screen->findWindow (id))
              w->close (screen->getCurrentTime ());
          }
          return;
        }
        break;

      case MotionNotify:
        if (event->xmotion.root == screen->root ())
        {
          now = Clock::now ();
          /* Only once fully open and still. */
          if (openness.done (now) && openness.target () == 1)
            setHover (itemAt (event->xmotion.x_root, event->xmotion.y_root));
        }
        break;
    }
  }

  screen->handleEvent (event);
}

void
VistaScreen::preparePaint (int ms)
{
  now = Clock::now ();
  openNow = openness.current (now);
  detail = detailAlpha (detailFrom, openness.target () > 0.5f,
                        openness.elapsed (now), openness.length ());
  cScreen->preparePaint (ms);
}

void
VistaScreen::donePaint ()
{
  bool moving = !openness.done (now) || !relayoutFade.done (now);
  for (const Item &item : items)
    moving |= !item.lift.done (now);

  if (moving)
    cScreen->damageScreen ();
  else if (!grab && openness.target () == 0)
    finishClose ();

  cScreen->donePaint ();
}

void
VistaScreen::damageRegion (const CompRegion &region)
{
  /* The overview covers the output, so any change repaints all of it. */
  if (!inDamage)
  {
    inDamage = true;
    cScreen->damageScreen ();
    inDamage = false;
    return;
  }
  cScreen->damageRegion (region);
}

bool
VistaScreen::glPaintOutput (const GLScreenPaintAttrib &attrib,
                            const GLMatrix &transform, const CompRegion &region,
                            CompOutput *output, unsigned int mask)
{
  mask |= PAINT_SCREEN_WITH_TRANSFORMED_WINDOWS_MASK;
  if (!gScreen->glPaintOutput (attrib, transform, region, output, mask))
    return false;

  GLMatrix sTransform (transform);
  sTransform.toScreenSpace (output, -DEFAULT_Z_CAMERA);

  drawBackdrop (sTransform, openNow);

  painting = true;
  for (CompWindow *w : cScreen->getWindowPaintList ())
  {
    if (!w->destroyed () && w->isViewable () && findItem (w->id ()))
    {
      GLWindow *gw = GLWindow::get (w);
      gw->glPaint (gw->paintAttrib (), sTransform, CompRegion::infinite (), 0);
    }
  }
  painting = false;
  return true;
}

void
VistaScreen::drawBackdrop (const GLMatrix &transform, float opacity)
{
  fillRect (transform, RectF (primary), 0.1f, 0.1f, 0.12f, 0.8f * opacity);
}

const CompOutput &
VistaScreen::primaryOutput () const
{
  const CompOutput::vector &outputs = screen->outputDevs ();
  Display *dpy = screen->dpy ();
  int event, error;

  if (XRRQueryExtension (dpy, &event, &error))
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
  gWindow (GLWindow::get (w))
{
  WindowInterface::setHandler (window, false);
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
  window->windowNotifySetEnabled (this, on);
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
    if (!vs->paintingItems ())
      return gWindow->glPaint (attrib, transform, region, mask | PAINT_WINDOW_NO_CORE_INSTANCE_MASK);

    RectF r = vs->itemRect (*item);
    CompRect frame = window->borderRect ();
    float scale = r.width / std::max (frame.width (), 1);
    GLMatrix wTransform (transform);
    wTransform.translate (r.x, r.y, 0);
    wTransform.scale (scale, scale, 1);
    wTransform.translate (-frame.x (), -frame.y (), 0);
    return gWindow->glPaint (attrib, wTransform, region, mask | PAINT_WINDOW_TRANSFORMED_MASK);
  }

  if (window->outputRect ().intersects (vs->primaryRect ()))
  {
    GLWindowPaintAttrib faded (attrib);
    faded.opacity = faded.opacity * vs->detailOpacity ();
    if (faded.opacity == 0)
      mask |= PAINT_WINDOW_NO_CORE_INSTANCE_MASK;
    return gWindow->glPaint (faded, transform, region, mask);
  }

  return gWindow->glPaint (attrib, transform, region, mask);
}

void
VistaWindow::windowNotify (CompWindowNotify n)
{
  switch (n)
  {
    case CompWindowNotifyUnmap:
    case CompWindowNotifyHide:
    case CompWindowNotifyMinimize:
    case CompWindowNotifyBeforeDestroy:
      VistaScreen::get (screen)->windowGone (window);
      break;
    default:
      break;
  }
  window->windowNotify (n);
}

bool
VistaPluginVTable::init ()
{
  return CompPlugin::checkPluginABI ("core", CORE_ABIVERSION) &&
         CompPlugin::checkPluginABI ("composite", COMPIZ_COMPOSITE_ABI) &&
         CompPlugin::checkPluginABI ("opengl", COMPIZ_OPENGL_ABI);
}
