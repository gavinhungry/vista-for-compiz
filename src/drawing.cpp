#include "drawing.h"

#include <cmath>

namespace vista
{

void
roundedRect (cairo_t *cr, double x, double y, double w, double h, double r)
{
  cairo_new_sub_path (cr);
  cairo_arc (cr, x + w - r, y + r, r, -M_PI / 2, 0);
  cairo_arc (cr, x + w - r, y + h - r, r, 0, M_PI / 2);
  cairo_arc (cr, x + r, y + h - r, r, M_PI / 2, M_PI);
  cairo_arc (cr, x + r, y + r, r, M_PI, 3 * M_PI / 2);
  cairo_close_path (cr);
}

GLTexture::List
toTexture (cairo_surface_t *surface, int width, int height)
{
  cairo_surface_flush (surface);
  return GLTexture::imageBufferToTexture (
    reinterpret_cast<const char *> (cairo_image_surface_get_data (surface)),
    CompSize (width, height));
}

void
drawTexture (const GLMatrix &transform, const GLTexture::List &textures,
             const RectF &rect, int width, int height, float opacity)
{
  GLushort color[4];
  color[0] = color[1] = color[2] = color[3] = opacity * 0xffff;

  for (GLTexture *tex : textures)
  {
    const GLTexture::Matrix &m = tex->matrix ();
    GLfloat vertices[] = {
      rect.x, rect.y, 0,
      rect.x, rect.y + rect.height, 0,
      rect.x + rect.width, rect.y, 0,
      rect.x + rect.width, rect.y + rect.height, 0,
    };
    GLfloat coords[] = {
      COMP_TEX_COORD_X (m, 0), COMP_TEX_COORD_Y (m, 0),
      COMP_TEX_COORD_X (m, 0), COMP_TEX_COORD_Y (m, height),
      COMP_TEX_COORD_X (m, width), COMP_TEX_COORD_Y (m, 0),
      COMP_TEX_COORD_X (m, width), COMP_TEX_COORD_Y (m, height),
    };

    tex->enable (GLTexture::Good);
    GLVertexBuffer *stream = GLVertexBuffer::streamingBuffer ();
    stream->begin (GL_TRIANGLE_STRIP);
    stream->addColors (1, color);
    stream->addVertices (4, vertices);
    stream->addTexCoords (0, 4, coords);
    if (stream->end ())
      stream->render (transform);
    tex->disable ();
  }
}

}
