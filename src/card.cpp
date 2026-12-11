#include "card.h"

#include <cmath>
#include <string>
#include <vector>

#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <cairo.h>
#include <pango/pangocairo.h>

#include <core/icon.h>
#include <core/screen.h>

namespace vista
{

namespace
{

const double RADIUS = 8;
const int ICON_SIZE = 64;
const int TEXT_HEIGHT = 24;
const int TEXT_GAP = 8;
const int TEXT_PADDING = 8;
const int FONT_SIZE = 14;

std::string
windowTitle (Window id)
{
  Display *dpy = screen->dpy ();
  Atom type;
  int format;
  unsigned long n, after;
  unsigned char *data = NULL;
  Atom name = XInternAtom (dpy, "_NET_WM_NAME", False);
  Atom utf8 = XInternAtom (dpy, "UTF8_STRING", False);
  if (XGetWindowProperty (dpy, id, name, 0, 1024, False, utf8, &type, &format,
                          &n, &after, &data) == Success && data)
  {
    std::string title (reinterpret_cast<char *> (data), n);
    XFree (data);
    if (!title.empty ())
      return title;
  }

  XTextProperty text;
  std::string title;
  if (XGetWMName (dpy, id, &text) && text.value)
  {
    char **list = NULL;
    int count = 0;
    if (Xutf8TextPropertyToTextList (dpy, &text, &list, &count) >= Success &&
        count > 0 && list)
      title = list[0];
    if (list)
      XFreeStringList (list);
    XFree (text.value);
  }
  return title;
}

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

void
Card::render (CompWindow *window, int w, int h)
{
  w = std::max (w, 1);
  h = std::max (h, 1);
  if (w == width && h == height && !frame.empty ())
    return;
  width = w;
  height = h;

  cairo_surface_t *surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, w, h);
  cairo_t *cr = cairo_create (surface);

  /* The background and its border. */
  roundedRect (cr, 0.5, 0.5, w - 1, h - 1, RADIUS);
  cairo_set_source_rgb (cr, 48 / 255.0, 48 / 255.0, 54 / 255.0);
  cairo_fill_preserve (cr);
  cairo_set_source_rgb (cr, 72 / 255.0, 72 / 255.0, 80 / 255.0);
  cairo_set_line_width (cr, 1);
  cairo_stroke (cr);
  frame = toTexture (surface, w, h);

  /* The icon and title, centred together. */
  cairo_save (cr);
  cairo_set_operator (cr, CAIRO_OPERATOR_CLEAR);
  cairo_paint (cr);
  cairo_restore (cr);

  int iconSize = std::max (std::min ({ ICON_SIZE, h / 3, w / 2 }), 1);
  double top = std::round ((h - (iconSize + TEXT_GAP + TEXT_HEIGHT)) / 2.0);
  if (CompIcon *icon = window->getIcon (iconSize, iconSize))
  {
    cairo_surface_t *image = cairo_image_surface_create_for_data (
      icon->data (), CAIRO_FORMAT_ARGB32, icon->width (), icon->height (),
      icon->width () * 4);
    double scale = (double) iconSize / std::max (icon->width (), icon->height ());
    cairo_save (cr);
    cairo_translate (cr, std::round ((w - icon->width () * scale) / 2),
                     top + std::round ((iconSize - icon->height () * scale) / 2));
    cairo_scale (cr, scale, scale);
    cairo_set_source_surface (cr, image, 0, 0);
    cairo_pattern_set_filter (cairo_get_source (cr), CAIRO_FILTER_GOOD);
    cairo_paint (cr);
    cairo_restore (cr);
    cairo_surface_destroy (image);
  }

  /* Subpixel antialiasing needs an opaque background to land on. */
  cairo_font_options_t *options = cairo_font_options_create ();
  cairo_font_options_set_antialias (options, CAIRO_ANTIALIAS_GRAY);
  cairo_set_font_options (cr, options);
  cairo_font_options_destroy (options);

  PangoLayout *layout = pango_cairo_create_layout (cr);
  PangoFontDescription *font = pango_font_description_from_string ("Sans");
  pango_font_description_set_absolute_size (font, FONT_SIZE * PANGO_SCALE);
  pango_layout_set_font_description (layout, font);
  pango_font_description_free (font);
  std::string title = windowTitle (window->id ());
  pango_layout_set_text (layout, title.c_str (), -1);
  pango_layout_set_width (layout, std::max (w - 2 * TEXT_PADDING, 1) * PANGO_SCALE);
  pango_layout_set_ellipsize (layout, PANGO_ELLIPSIZE_END);
  pango_layout_set_single_paragraph_mode (layout, TRUE);
  pango_layout_set_alignment (layout, PANGO_ALIGN_CENTER);
  int textWidth, textHeight;
  pango_layout_get_pixel_size (layout, &textWidth, &textHeight);
  double textTop = top + iconSize + TEXT_GAP + (TEXT_HEIGHT - textHeight) / 2.0;
  cairo_move_to (cr, TEXT_PADDING, std::round (textTop));
  cairo_set_source_rgb (cr, 230 / 255.0, 230 / 255.0, 235 / 255.0);
  pango_cairo_show_layout (cr, layout);
  g_object_unref (layout);
  face = toTexture (surface, w, h);

  cairo_destroy (cr);
  cairo_surface_destroy (surface);
}

void
Card::draw (const GLMatrix &transform, const RectF &rect, const RectF &base,
            float opacity) const
{
  if (frame.empty () || opacity <= 0)
    return;

  GLint src, dst;
  glGetIntegerv (GL_BLEND_SRC, &src);
  glGetIntegerv (GL_BLEND_DST, &dst);
  glEnable (GL_BLEND);
  glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  drawTexture (transform, frame, rect, width, height, opacity);
  drawTexture (transform, face, base, width, height, opacity);
  glBlendFunc (src, dst);
  glDisable (GL_BLEND);
}

}

namespace vista
{

void
Label::render (const std::string &text)
{
  if (text == drawn && !texture.empty ())
    return;
  drawn = text;

  /* Measure first, on a scratch surface. */
  cairo_surface_t *scratch = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, 1, 1);
  cairo_t *cr = cairo_create (scratch);
  PangoLayout *layout = pango_cairo_create_layout (cr);
  PangoFontDescription *font = pango_font_description_from_string ("Sans");
  pango_font_description_set_absolute_size (font, 12 * PANGO_SCALE);
  pango_layout_set_font_description (layout, font);
  pango_font_description_free (font);
  pango_layout_set_text (layout, text.c_str (), -1);
  pango_layout_get_pixel_size (layout, &w, &h);
  cairo_destroy (cr);
  cairo_surface_destroy (scratch);
  w = std::max (w, 1);
  h = std::max (h, 1);

  cairo_surface_t *surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, w, h);
  cr = cairo_create (surface);
  cairo_font_options_t *options = cairo_font_options_create ();
  cairo_font_options_set_antialias (options, CAIRO_ANTIALIAS_GRAY);
  cairo_set_font_options (cr, options);
  cairo_font_options_destroy (options);
  pango_cairo_update_layout (cr, layout);
  cairo_set_source_rgba (cr, 1, 1, 1, 0.6);
  pango_cairo_show_layout (cr, layout);
  g_object_unref (layout);
  texture = toTexture (surface, w, h);
  cairo_destroy (cr);
  cairo_surface_destroy (surface);
}

void
Label::draw (const GLMatrix &transform, float x, float y, float opacity) const
{
  if (texture.empty () || opacity <= 0)
    return;

  GLint src, dst;
  glGetIntegerv (GL_BLEND_SRC, &src);
  glGetIntegerv (GL_BLEND_DST, &dst);
  glEnable (GL_BLEND);
  glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  drawTexture (transform, texture, RectF (x, y, w, h), w, h, opacity);
  glBlendFunc (src, dst);
  glDisable (GL_BLEND);
}

}
