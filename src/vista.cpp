#include "vista.h"

#include <X11/extensions/Xrandr.h>

COMPIZ_PLUGIN_20090315 (vista, VistaPluginVTable);

VistaScreen::VistaScreen (CompScreen *s) :
  PluginClassHandler<VistaScreen, CompScreen> (s),
  grab (0),
  escape (XKeysymToKeycode (s->dpy (), XK_Escape))
{
  ScreenInterface::setHandler (screen, false);

  auto initiate = [this] (CompAction *, CompAction::State, CompOption::Vector &) {
    return toggle ();
  };
  optionSetInitiateKeyInitiate (initiate);
  optionSetInitiateEdgeInitiate (initiate);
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
  if (screen->otherGrabExist ("vista", NULL))
    return false;

  grab = screen->pushGrab (screen->normalCursor (), "vista");
  if (!grab)
    return false;

  screen->handleEventSetEnabled (this, true);

  const CompOutput &output = primaryOutput ();
  const CompRect &work = output.workArea ();
  compLogMessage ("vista", CompLogLevelInfo,
                  "open on output %s, work area %dx%d+%d+%d",
                  output.name ().c_str (), work.width (), work.height (),
                  work.x (), work.y ());
  return true;
}

void
VistaScreen::close ()
{
  if (!grab)
    return;

  screen->removeGrab (grab, NULL);
  grab = 0;
  screen->handleEventSetEnabled (this, false);

  compLogMessage ("vista", CompLogLevelInfo, "close");
}

void
VistaScreen::handleEvent (XEvent *event)
{
  switch (event->type)
  {
    case KeyPress:
      if (event->xkey.root == screen->root () && event->xkey.keycode == escape)
      {
        close ();
        return;
      }
      break;
    case ButtonPress:
      if (event->xbutton.root == screen->root ())
      {
        close ();
        return;
      }
      break;
  }

  screen->handleEvent (event);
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

bool
VistaPluginVTable::init ()
{
  return CompPlugin::checkPluginABI ("core", CORE_ABIVERSION) &&
         CompPlugin::checkPluginABI ("composite", COMPIZ_COMPOSITE_ABI) &&
         CompPlugin::checkPluginABI ("opengl", COMPIZ_OPENGL_ABI);
}
