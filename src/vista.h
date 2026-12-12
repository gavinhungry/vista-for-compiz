#ifndef VISTA_VISTA_H
#define VISTA_VISTA_H

#include <memory>
#include <unordered_map>
#include <vector>

#include <core/core.h>
#include <core/pluginclasshandler.h>

#include <composite/composite.h>
#include <opengl/opengl.h>

#include "anim.h"
#include "backdrop.h"
#include "card.h"
#include "layout.h"
#include "nav.h"
#include "offscreen.h"
#include "search.h"
#include "searchbox.h"
#include "typing.h"
#include "vista_options.h"

namespace vista
{

inline RectF
toRectF (const CompRect &r)
{
  return RectF (r.x (), r.y (), r.width (), r.height ());
}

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
  /* Shown as a card while minimized. */
  std::shared_ptr<Card> card;
  /* Its title and application names, for the filter. */
  WindowNames names;
  /* Whether it matches the filter, and its fade in and out as that
   * changes. */
  bool matching = true;
  Fade shown = Fade (1);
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
    void outputChangeNotify () override;
    void preparePaint (int) override;
    void donePaint () override;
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
    /* Where an item is drawn this frame, without and with its hover lift. */
    vista::RectF baseRect (const vista::Item &) const;
    vista::RectF itemRect (const vista::Item &) const;
    /* How strongly an item shows: filtered out, it fades, but returns as
     * the overview closes. */
    float itemOpacity (const vista::Item &) const;
    const CompRect &primaryRect () const { return primary; }
    /* The blurred wallpaper, for blur's place behind translucent windows
     * drawn offscreen, if blur is in use. */
    const vista::Offscreen::Behind *behind () const;

    void windowGone (CompWindow *);
    void stackInputShield ();
    void windowMinimized (CompWindow *);
    void windowRestored (CompWindow *);
    void windowMapped (CompWindow *);
    void windowMoved (CompWindow *, bool resized);

    CompositeScreen *cScreen;
    GLScreen *gScreen;

  private:
    /* The output the overview covers: the RandR primary, or the first. */
    const CompOutput &primaryOutput () const;
    void layoutOutput (const CompOutput &);
    bool isCandidate (CompWindow *);
    void addWindow (CompWindow *);
    void setShown (bool);
    void placeSearch ();
    void fontChanged ();
    void relayout (bool animate);
    void finishClose ();
    void releaseGrab ();
    void paintOverview (const GLMatrix &, const CompRect &clip);
    vista::Item *itemAt (int x, int y);
    void updateCursor ();
    enum class Focus { Filter, Keyboard, Mouse };
    void setHover (vista::Item *);
    void setHighlight (Window, Focus);
    void updateLifts ();
    void updateFilter (vista::Item *changedItem = NULL);
    void moveHighlight (vista::Direction);
    void cycleHighlight (bool backwards);
    void resetBlink ();
    bool blinkCaret ();
    void pressBox (const XButtonEvent &, vista::SearchBox::Hit);
    bool editKey (KeySym, bool ctrl, bool shift);
    bool handleKey (XKeyEvent &);
    void activate (vista::Item &);

    CompScreen::GrabHandle grab;
    Window inputShield = None;
    int randrEvent = -1;
    bool outputChanged = false;
    /* The cursor the grab shows. */
    Cursor cursor;
    bool shown;
    bool painting;
    std::vector<vista::Item> items;
    std::unordered_map<Window, size_t> itemIndex;
    vista::Layout grid;
    std::vector<Window> gridWindows;
    CompRect primary;
    CompRect work;
    vista::Backdrop backdrop;
    mutable vista::Offscreen::Behind behindInfo;
    bool backdropStale;
    vista::Rect area;
    vista::SearchBox searchBox;
    /* The filter's text. */
    vista::Field field;
    std::string query;
    vista::Typing typing;
    /* The part of the box under the mouse, and the one pressed. */
    vista::SearchBox::Hit searchHover = vista::SearchBox::Hit::Outside;
    vista::SearchBox::Hit pressedBox = vista::SearchBox::Hit::Outside;
    /* Selecting text by dragging from it. */
    bool dragging = false;
    /* For double and triple clicks. */
    Time lastClick = 0;
    int lastClickX = 0, lastClickY = 0, clicks = 0;
    bool caretOn = true;
    CompTimer blink;
    vista::Clock::time_point blinkStart;

    /* The frame time, and the eased state at it. */
    vista::Clock::time_point now;
    vista::Fade openness;
    vista::Fade relayoutFade;
    float detail;
    float detailFrom;
    float openNow;

    /* Hover starts on the first real pointer move after opening or using
     * the keyboard. */
    CompPoint lastCursor;
    bool hoverActive = false;
    /* Hover can highlight a window while the filter still has focus. */
    Focus focus = Focus::Filter;
    Window highlight;
    Window pressed;
    /* How long to expect a confirmation dialog after each close request. */
    std::unordered_map<Window, vista::Clock::time_point> closing;
    unsigned int pressedButton;
};

class VistaWindow :
  public PluginClassHandler<VistaWindow, CompWindow>,
  public WindowInterface,
  public CompositeWindowInterface,
  public GLWindowInterface
{
  public:
    explicit VistaWindow (CompWindow *);
    ~VistaWindow ();

    bool glPaint (const GLWindowPaintAttrib &, const GLMatrix &,
                  const CompRegion &, unsigned int) override;
    bool damageRect (bool, const CompRect &) override;
    void windowNotify (CompWindowNotify) override;
    void resizeNotify (int, int, int, int) override;
    void moveNotify (int, int, bool) override;

    void setHooks (bool);

    CompWindow *window;
    CompositeWindow *cWindow;
    GLWindow *gWindow;

  private:
    vista::Offscreen offscreen;
    /* Whether the window has changed since it was last drawn offscreen. */
    bool stale;
};

class VistaPluginVTable :
  public CompPlugin::VTableForScreenAndWindow<VistaScreen, VistaWindow>
{
  public:
    bool init () override;
};

#endif
