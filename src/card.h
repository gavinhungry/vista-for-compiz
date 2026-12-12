#ifndef VISTA_CARD_H
#define VISTA_CARD_H

#include <string>

#include <core/window.h>
#include <opengl/opengl.h>

#include "geometry.h"

namespace vista
{

/* A window's title, UTF-8. */
std::string windowTitle (Window id);

/* A minimized window in the overview: a rounded card with the window's
 * icon and title. */
class Card
{
  public:
    /* Draws the card for `window` at `width` x `height`, if it isn't
     * already that size. */
    void render (CompWindow *window, const std::string &title, int width, int height);

    /* Draws it at `rect`. The background grows with the hover lift; the
     * icon and title stay at `base`, the size they were drawn at, so they
     * stay sharp. */
    void draw (const GLMatrix &transform, const RectF &rect, const RectF &base,
               float opacity) const;

    /* Makes the next render draw it again, for a new title or icon. */
    void invalidate () { width = height = 0; }

  private:
    GLTexture::List frame, face;
    int width = 0, height = 0;
};

}

#endif
