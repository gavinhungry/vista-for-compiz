#ifndef VISTA_CARD_H
#define VISTA_CARD_H

#include <string>

#include <core/window.h>
#include <opengl/opengl.h>

#include "geometry.h"

namespace vista
{

/* A minimized window in the overview: a rounded card with the window's
 * icon and title. */
class Card
{
  public:
    /* Draws the card for `window` at `width` x `height`, if it isn't
     * already that size. */
    void render (CompWindow *window, int width, int height);

    /* Draws it at `rect`. The background grows with the hover lift; the
     * icon and title stay at `base`, the size they were drawn at, so they
     * stay sharp. */
    void draw (const GLMatrix &transform, const RectF &rect, const RectF &base,
               float opacity) const;

  private:
    GLTexture::List frame, face;
    int width = 0, height = 0;
};

/* A line of small text, drawn once. */
class Label
{
  public:
    void render (const std::string &text);
    int width () const { return w; }
    int height () const { return h; }
    void draw (const GLMatrix &transform, float x, float y, float opacity) const;

  private:
    GLTexture::List texture;
    std::string drawn;
    int w = 0, h = 0;
};

}

#endif
