#ifndef VISTA_OFFSCREEN_H
#define VISTA_OFFSCREEN_H

#include <core/rect.h>
#include <core/window.h>
#include <opengl/opengl.h>

#include "geometry.h"

namespace vista
{

/* A window drawn at full size into a texture of its own, to be shrunk as one
 * picture. Drawn shrunk directly, its pieces (the contents and each part of
 * its decoration) would each be filtered on their own, leaving seams and
 * bleeding between them. */
class Offscreen
{
  public:
    ~Offscreen ();

    /* What's captured, in screen coordinates: the window with its
     * decoration and shadow, and a transparent margin. */
    static CompRect captureRect (CompWindow *);

    /* Draws the window into the texture, then the texture at `dest` (in
     * screen space, whole pixels), with each screen pixel the average of
     * the texture pixels it covers. The window is redrawn every time: on
     * some drivers, a texture drawn in an earlier frame showed nothing.
     * Returns false if it couldn't be drawn this way, for the caller to
     * draw the window directly. Call while painting. */
    bool paint (CompWindow *, const GLMatrix &transform, const CompRect &dest,
                float opacity);

    void release ();

  private:
    bool update (CompWindow *);
    void draw (const GLMatrix &transform, const CompRect &dest, float opacity);
    void diagnose ();

    GLuint fbo = 0, tex = 0;
    int width = 0, height = 0;
    /* For diagnose: how many pixels in the texture's middle row had
     * anything after the first update, and how many updates there have
     * been. */
    int drawnPixels = 0;
    int updates = 0;
};

}

#endif
