#ifndef VISTA_VISTA_H
#define VISTA_VISTA_H

#include <core/core.h>
#include <core/pluginclasshandler.h>

#include <composite/composite.h>
#include <opengl/opengl.h>

#include "vista_options.h"

class VistaScreen :
  public PluginClassHandler<VistaScreen, CompScreen>,
  public ScreenInterface,
  public VistaOptions
{
  public:
    explicit VistaScreen (CompScreen *);
    ~VistaScreen ();

    void handleEvent (XEvent *) override;

    bool toggle ();
    bool open ();
    void close ();

  private:
    /* The output the overview covers: the RandR primary, or the first. */
    const CompOutput &primaryOutput () const;

    CompScreen::GrabHandle grab;
    KeyCode escape;
};

class VistaPluginVTable :
  public CompPlugin::VTableForScreen<VistaScreen>
{
  public:
    bool init () override;
};

#endif
