#ifndef VISTA_VISTA_H
#define VISTA_VISTA_H

#include <vector>

#include <core/core.h>
#include <core/pluginclasshandler.h>

#include <composite/composite.h>
#include <opengl/opengl.h>

#include "anim.h"
#include "backdrop.h"
#include "layout.h"
#include "vista_options.h"

namespace vista
{

struct RectF
{
  float x = 0, y = 0, width = 0, height = 0;

  RectF () {}
  RectF (float x, float y, float width, float height) :
    x (x), y (y), width (width), height (height) {}
  explicit RectF (const CompRect &r) :
    x (r.x ()), y (r.y ()), width (r.width ()), height (r.height ()) {}
  explicit RectF (const Rect &r) :
    x (r.left), y (r.top), width (r.width ()), height (r.height ()) {}

  static RectF lerp (const RectF &a, const RectF &b, float t)
  {
    return RectF (a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                  a.width + (b.width - a.width) * t,
                  a.height + (b.height - a.height) * t);
  }

  /* Grown by `px` at each end of its longer side, keeping its aspect. */
  RectF grown (float px) const
  {
    float s = 2 * px / std::max (std::max (width, height), 1.0f);
    float dw = width * s, dh = height * s;
    return RectF (x - dw / 2, y - dh / 2, width + dw, height + dh);
  }

  bool contains (float px, float py) const
  {
    return px >= x && px < x + width && py >= y && py < y + height;
  }
};

/* A window in the overview. */
struct Item
{
  Window id;
  /* Its frame, as given to the layout. */
  Rect frame;
  /* Where it's drawn when closed, and in the overview; and where it was in
   * the overview before the last relayout. */
  RectF from, to, prevTo;
  /* Hover effect, 0..1: grown when hovered. */
  Fade lift;
};

}

class VistaScreen :
  public PluginClassHandler<VistaScreen, CompScreen>,
  public ScreenInterface,
  public CompositeScreenInterface,
  public GLScreenInterface,
  public VistaOptions
{
  public:
    explicit VistaScreen (CompScreen *);
    ~VistaScreen ();

    void handleEvent (XEvent *) override;
    void preparePaint (int) override;
    void donePaint () override;
    void damageRegion (const CompRegion &) override;
    bool glPaintOutput (const GLScreenPaintAttrib &, const GLMatrix &,
                        const CompRegion &, CompOutput *, unsigned int) override;

    bool toggle ();
    bool open ();
    void close ();

    /* Whether the overview is showing, including while it animates closed. */
    bool visible () const { return shown; }
    vista::Item *findItem (Window id);
    /* Opacity of windows outside the overview, on the primary output. */
    float detailOpacity () const { return detail; }
    bool paintingItems () const { return painting; }
    /* Where an item is drawn this frame. */
    vista::RectF itemRect (const vista::Item &) const;
    const CompRect &primaryRect () const { return primary; }

    void windowGone (CompWindow *);

    CompositeScreen *cScreen;
    GLScreen *gScreen;

  private:
    /* The output the overview covers: the RandR primary, or the first. */
    const CompOutput &primaryOutput () const;
    bool isCandidate (CompWindow *);
    void setShown (bool);
    void relayout (bool animate);
    void finishClose ();
    vista::Item *itemAt (int x, int y);
    void setHover (vista::Item *);
    void activate (vista::Item &);

    CompScreen::GrabHandle grab;
    bool shown;
    bool painting;
    std::vector<vista::Item> items;
    CompRect primary;
    vista::Backdrop backdrop;
    bool backdropStale;
    vista::Rect area;

    /* The frame time, and the eased state at it. */
    vista::Clock::time_point now;
    vista::Fade openness;
    vista::Fade relayoutFade;
    float detail;
    float detailFrom;
    float openNow;

    Window hovered;
    Window pressed;
    unsigned int pressedButton;
    bool inDamage;
};

class VistaWindow :
  public PluginClassHandler<VistaWindow, CompWindow>,
  public WindowInterface,
  public GLWindowInterface
{
  public:
    explicit VistaWindow (CompWindow *);
    ~VistaWindow ();

    bool glPaint (const GLWindowPaintAttrib &, const GLMatrix &,
                  const CompRegion &, unsigned int) override;
    void windowNotify (CompWindowNotify) override;

    void setHooks (bool);

    CompWindow *window;
    GLWindow *gWindow;
};

class VistaPluginVTable :
  public CompPlugin::VTableForScreenAndWindow<VistaScreen, VistaWindow>
{
  public:
    bool init () override;
};

#endif
