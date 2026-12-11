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

    /* Redraws the window into the texture if it's `stale` or has changed
     * size. Call while painting. */
    void update (CompWindow *, bool stale);

    /* Draws the texture at `dest` (in screen space, whole pixels), with each
     * screen pixel the average of the texture pixels it covers. */
    void draw (const GLMatrix &transform, const CompRect &dest, float opacity);

    void release ();

  private:
    GLuint fbo = 0, tex = 0;
    int width = 0, height = 0;
};

}

#endif
