#include "card.h"
#include "drawing.h"
#include "glstate.h"

#include <cmath>
#include <limits>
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

}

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
  /* The length is in 32-bit units. Read the whole title so a fixed byte
   * cutoff can't split a character or hide a match near the end. */
  if (XGetWindowProperty (dpy, id, name, 0, std::numeric_limits<int>::max () / 4,
                          False, utf8, &type, &format,
                          &n, &after, &data) == Success && data)
  {
    std::string title;
    if (type == utf8 && format == 8 && n)
    {
      gchar *valid = g_utf8_make_valid (reinterpret_cast<char *> (data), n);
      title = valid;
      g_free (valid);
    }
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
Card::render (CompWindow *window, const std::string &title, int w, int h)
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

  /* The icon and title, centered together. */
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

  TextureBlend blend;
  drawTexture (transform, frame, rect, width, height, opacity);
  drawTexture (transform, face, base, width, height, opacity);
}

}
