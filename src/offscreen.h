#ifndef VISTA_OFFSCREEN_H
#define VISTA_OFFSCREEN_H

#include <memory>

#include <core/rect.h>
#include <core/window.h>
#include <opengl/framebufferobject.h>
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
    /* What to show behind the window's translucent parts: a texture
     * covering `area`, in screen coordinates. */
    struct Behind
    {
      GLuint texture;
      CompRect area;
    };

    /* What's captured, in screen coordinates: the window with its
     * decoration and shadow, and a transparent margin. */
    static CompRect captureRect (CompWindow *);

    /* Draws the window into the texture if it's `stale` or has changed
     * size, then the texture at `dest` (in screen space, whole pixels), with
     * each screen pixel the average of the texture pixels it covers, and
     * `behind` (if any) behind its translucent parts. Returns false if it couldn't be drawn this way, for the caller to
     * draw the window directly. Call while painting. */
    bool paint (CompWindow *, bool stale, const GLMatrix &transform,
                const CompRect &dest, float opacity, const Behind *behind);

    void release ();

  private:
    bool update (CompWindow *, bool stale);
    void draw (CompWindow *, const GLMatrix &transform, const CompRect &dest,
               float opacity, const Behind *behind);

    std::unique_ptr<GLFramebufferObject> fbo;
    int width = 0, height = 0;
};

}

#endif
