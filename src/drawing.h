#ifndef VISTA_DRAWING_H
#define VISTA_DRAWING_H

#include <cairo.h>

#include <opengl/opengl.h>

#include "geometry.h"

namespace vista
{

/* Adds a rectangle with rounded corners of radius `r` to the path. */
void roundedRect (cairo_t *cr, double x, double y, double w, double h, double r);

/* Turns a Cairo image of `width` x `height` into textures. */
GLTexture::List toTexture (cairo_surface_t *surface, int width, int height);

/* Draws textures made by toTexture at `rect`, in screen space. Expects
 * blending with premultiplied alpha to be on. */
void drawTexture (const GLMatrix &transform, const GLTexture::List &textures,
                  const RectF &rect, int width, int height, float opacity);

}

#endif
