#include "searchbox.h"
#include "drawing.h"
#include "glstate.h"

#include <cmath>
#include <cstring>

#include <pango/pangocairo.h>

namespace vista
{

namespace
{

/* The icons sit at the centers of the pill's rounded ends, the text a gap
 * away from them. Without the clear button, the text ends PADDING from the
 * right edge. */
const int ICON_SIZE = 13;
const int TEXT_GAP = 8;
const int PADDING = 14;
/* Space above and below a line of text in the box, at least. */
const int TEXT_PADDING = 9;
/* The space between the clear button's round highlight on hover and the
 * pill's edge, all the way round its end. */
const double CLEAR_HIGHLIGHT_GAP = 5;
/* Between the caret and the placeholder. */
const int PLACEHOLDER_GAP = 2;
const char *PLACEHOLDER = "Type to filter windows";

/* GNOME Shell's overview, which is always dark: the entry's background
 * (the light foreground mixed into the dark background), lighter on
 * hover. */
const double FILL[3] = { 58 / 255.0, 58 / 255.0, 62 / 255.0 };
const double FILL_HOVER[3] = { 68 / 255.0, 68 / 255.0, 72 / 255.0 };
const double FILL_ALPHA = 0.92;
/* A soft shadow extending equally beyond every edge of the pill. */
const int SHADOW = 8;
/* Behind the accent ring, a 1 px border a little darker than the fill. */
const double BORDER[3] = { 48 / 255.0, 48 / 255.0, 52 / 255.0 };
/* Text, the placeholder and icons are the foreground at this strength,
 * until focused or hovered. */
const double DIM = 0.7;
const double FOCUSED_PLACEHOLDER = 0.55;
const double FOREGROUND[3] = { 250 / 255.0, 250 / 255.0, 251 / 255.0 };

/* Medium weight, unless `family` gives a style that says otherwise. */
PangoLayout *
makeLayout (cairo_t *cr, const std::string &text, const std::string &family, double size)
{
  PangoLayout *layout = pango_cairo_create_layout (cr);
  PangoFontDescription *font = pango_font_description_from_string (family.c_str ());
  if (!(pango_font_description_get_set_fields (font) & PANGO_FONT_MASK_FAMILY))
    pango_font_description_set_family (font, "Sans");
  if (!(pango_font_description_get_set_fields (font) & PANGO_FONT_MASK_WEIGHT))
    pango_font_description_set_weight (font, PANGO_WEIGHT_MEDIUM);
  pango_font_description_set_absolute_size (font, size * PANGO_SCALE);
  pango_layout_set_font_description (layout, font);
  pango_font_description_free (font);
  pango_layout_set_single_paragraph_mode (layout, TRUE);
  pango_layout_set_text (layout, text.c_str (), -1);
  return layout;
}

/* The x-coordinate of the caret before byte `index`, in pixels. */
double
caretX (PangoLayout *layout, size_t index)
{
  PangoRectangle pos;
  pango_layout_index_to_pos (layout, index, &pos);
  return (double) pos.x / PANGO_SCALE;
}

void
setForeground (cairo_t *cr, double alpha)
{
  cairo_set_source_rgba (cr, FOREGROUND[0], FOREGROUND[1], FOREGROUND[2], alpha);
}

/* The icons are drawn with 2 px lines, about their centers (cx, cy),
 * which are on pixel corners: the lens's edges and the lines' ends land
 * on whole pixels, so they stay sharp. */

/* A magnifying glass: a lens with a handle down to the right, ICON_SIZE
 * across. */
void
searchIcon (cairo_t *cr, double cx, double cy)
{
  cairo_set_line_width (cr, 2);
  cairo_set_line_cap (cr, CAIRO_LINE_CAP_ROUND);
  cairo_new_path (cr);
  cairo_arc (cr, cx - 1, cy - 1, 4, 0, 2 * M_PI);
  cairo_stroke (cr);
  cairo_move_to (cr, cx + 2, cy + 2);
  cairo_line_to (cr, cx + 5, cy + 5);
  cairo_stroke (cr);
}

/* A plain cross, 10 px across. */
void
clearIcon (cairo_t *cr, double cx, double cy)
{
  cairo_set_line_width (cr, 2);
  cairo_set_line_cap (cr, CAIRO_LINE_CAP_ROUND);
  cairo_new_path (cr);
  cairo_move_to (cr, cx - 4, cy - 4);
  cairo_line_to (cr, cx + 4, cy + 4);
  cairo_move_to (cr, cx + 4, cy - 4);
  cairo_line_to (cr, cx - 4, cy + 4);
  cairo_stroke (cr);
}

}

bool
SearchBox::State::operator== (const State &o) const
{
  return text == o.text && caret == o.caret && selection == o.selection &&
         focused == o.focused && caretOn == o.caretOn && hover == o.hover &&
         useAccent == o.useAccent && std::memcmp (accent, o.accent, sizeof accent) == 0;
}

void
SearchBox::setFont (const std::string &f, double size)
{
  if (f == family && size == fontSize)
    return;
  family = f;
  fontSize = size;
  drawn = false;
}

int
SearchBox::height () const
{
  cairo_surface_t *surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, 1, 1);
  cairo_t *cr = cairo_create (surface);
  PangoLayout *layout = makeLayout (cr, PLACEHOLDER, family, fontSize);
  PangoRectangle logical;
  pango_layout_get_pixel_extents (layout, NULL, &logical);
  g_object_unref (layout);
  cairo_destroy (cr);
  cairo_surface_destroy (surface);
  /* Even, so the icons' centers stay on pixel corners. */
  int needed = logical.height + 2 * TEXT_PADDING;
  return std::max (HEIGHT, needed + needed % 2);
}

void
SearchBox::place (const CompRect &rect)
{
  if (rect == box)
    return;
  box = rect;
  bounds = CompRect (box.x () - SHADOW, box.y () - SHADOW,
                     box.width () + 2 * SHADOW, box.height () + 2 * SHADOW);
  drawn = false;
  scroll = 0;
}

int
SearchBox::textLeft () const
{
  return box.height () / 2 + ICON_SIZE / 2 + TEXT_GAP;
}

int
SearchBox::textRight (bool clear) const
{
  return box.width () - (clear ? textLeft () : PADDING);
}

SearchBox::Hit
SearchBox::hit (int x, int y, const Field &field) const
{
  if (!box.contains (CompPoint (x, y)))
    return Hit::Outside;
  if (!field.empty () && x - box.x1 () >= textRight (true))
    return Hit::Clear;
  return Hit::Text;
}

size_t
SearchBox::positionAt (const Field &field, int x) const
{
  if (field.empty ())
    return 0;
  cairo_surface_t *surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, 1, 1);
  cairo_t *cr = cairo_create (surface);
  std::string text = field.utf8 ();
  PangoLayout *layout = makeLayout (cr, text, family, fontSize);
  double local = x - box.x1 () - textLeft () + scroll;
  int index, trailing;
  pango_layout_xy_to_index (layout, std::round (local * PANGO_SCALE), 0, &index, &trailing);
  g_object_unref (layout);
  cairo_destroy (cr);
  cairo_surface_destroy (surface);
  /* `trailing` is in characters: past the middle of one, after it. */
  return field.charOffset (index) + trailing;
}

void
SearchBox::update (const Field &field, bool focused, bool caretOn, Hit hover,
                   bool useAccent, const unsigned short accentColor[3])
{
  State state;
  state.text = field.utf8 ();
  state.caret = field.caret ();
  state.selection = field.selection ();
  state.focused = focused;
  state.caretOn = caretOn;
  state.hover = hover;
  state.useAccent = useAccent;
  if (useAccent)
    std::memcpy (state.accent, accentColor, sizeof state.accent);
  if (drawn && state == shown)
    return;
  shown = state;
  drawn = true;

  int w = std::max (box.width (), 1), h = std::max (box.height (), 1);
  double accent[3] = { accentColor[0] / 65535.0, accentColor[1] / 65535.0,
                       accentColor[2] / 65535.0 };
  cairo_surface_t *surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32,
                                                         bounds.width (), bounds.height ());
  cairo_t *cr = cairo_create (surface);
  cairo_translate (cr, SHADOW, SHADOW);

  /* Nest translucent pills for a gradual falloff around the curved ends
   * as well as the straight sides. */
  for (int i = SHADOW; i > 0; i--)
  {
    roundedRect (cr, -i, -i, w + 2 * i, h + 2 * i, h / 2.0 + i);
    cairo_set_source_rgba (cr, 0, 0, 0, 0.045 * (SHADOW + 1 - i) / SHADOW);
    cairo_fill (cr);
  }

  /* With accent enabled, the focused fill stops at the border's middle so
   * the border alone makes the edge. The accent ring sits just inside it. */
  bool accented = focused && useAccent;
  const double *fill = !focused && hover != Hit::Outside ? FILL_HOVER : FILL;
  double r = fill[0], g = fill[1], b = fill[2];
  if (accented)
  {
    r = FILL[0] * 0.95 + accent[0] * 0.05;
    g = FILL[1] * 0.95 + accent[1] * 0.05;
    b = FILL[2] * 0.95 + accent[2] * 0.05;
  }
  if (accented)
    roundedRect (cr, 0.5, 0.5, w - 1, h - 1, (h - 1) / 2.0);
  else
    roundedRect (cr, 0, 0, w, h, h / 2.0);
  cairo_set_source_rgba (cr, r, g, b, FILL_ALPHA);
  /* Replace the shadow inside the translucent fill. */
  cairo_set_operator (cr, CAIRO_OPERATOR_SOURCE);
  cairo_fill_preserve (cr);
  cairo_set_operator (cr, CAIRO_OPERATOR_OVER);
  if (accented)
  {
    cairo_set_line_width (cr, 1);
    cairo_set_source_rgb (cr, BORDER[0], BORDER[1], BORDER[2]);
    cairo_stroke (cr);
    roundedRect (cr, 1.5, 1.5, w - 3, h - 3, (h - 3) / 2.0);
    cairo_set_source_rgb (cr, accent[0], accent[1], accent[2]);
    cairo_stroke (cr);
  }
  cairo_new_path (cr);

  double foreground = focused ? 1 : DIM;
  double iconCenter = h / 2.0;
  setForeground (cr, DIM);
  searchIcon (cr, iconCenter, h / 2.0);
  bool clear = !field.empty ();
  if (clear)
  {
    /* Hovered, it's lit up like GNOME's flat buttons. */
    if (hover == Hit::Clear)
    {
      cairo_new_path (cr);
      cairo_arc (cr, w - iconCenter, h / 2.0, h / 2.0 - CLEAR_HIGHLIGHT_GAP, 0, 2 * M_PI);
      setForeground (cr, 0.1);
      cairo_fill (cr);
    }
    setForeground (cr, hover == Hit::Clear ? 1 : DIM);
    clearIcon (cr, w - iconCenter, h / 2.0);
  }

  /* Subpixel antialiasing needs an opaque background to land on. */
  cairo_font_options_t *options = cairo_font_options_create ();
  cairo_font_options_set_antialias (options, CAIRO_ANTIALIAS_GRAY);
  cairo_set_font_options (cr, options);
  cairo_font_options_destroy (options);

  int left = textLeft (), right = textRight (clear);
  PangoLayout *layout = makeLayout (cr, clear ? state.text : PLACEHOLDER, family, fontSize);
  PangoRectangle logical;
  pango_layout_get_pixel_extents (layout, NULL, &logical);
  double top = std::round ((h - logical.height) / 2.0);

  /* Scrolled just enough to keep the caret in view, and no further than
   * the end of the text. */
  double caret = clear ? caretX (layout, field.byteOffset (field.caret ())) : 0;
  double avail = right - left - 1;
  double textWidth = clear ? logical.width : 0;
  scroll = std::min (scroll, caret);
  scroll = std::max (scroll, caret - avail);
  scroll = std::max (std::min (scroll, textWidth - avail), 0.0);
  double x = left - std::round (scroll);

  cairo_save (cr);
  cairo_rectangle (cr, left, 0, right - left, h);
  cairo_clip (cr);
  auto [start, end] = field.selection ();
  if (focused && clear && start != end)
  {
    /* A single selection can span disjoint runs in bidirectional text. */
    PangoLayoutLine *line = pango_layout_get_line_readonly (layout, 0);
    int *ranges, count;
    pango_layout_line_get_x_ranges (line, field.byteOffset (start), field.byteOffset (end),
                                    &ranges, &count);
    for (int i = 0; i < count; i++)
    {
      double x1 = (double) ranges[2 * i] / PANGO_SCALE;
      double x2 = (double) ranges[2 * i + 1] / PANGO_SCALE;
      cairo_rectangle (cr, x + x1, top, x2 - x1, logical.height);
    }
    g_free (ranges);
    if (useAccent)
      cairo_set_source_rgba (cr, accent[0], accent[1], accent[2], 0.3);
    else
      setForeground (cr, 0.3);
    cairo_fill (cr);
  }
  cairo_move_to (cr, clear ? x : x + PLACEHOLDER_GAP, top);
  double placeholder = focused ? FOCUSED_PLACEHOLDER : DIM;
  setForeground (cr, clear ? foreground : placeholder);
  pango_cairo_show_layout (cr, layout);
  /* As in GNOME Shell, a selection replaces the caret. */
  if (focused && caretOn && start == end)
  {
    cairo_rectangle (cr, std::round (x + caret), top, 1, logical.height);
    setForeground (cr, 1);
    cairo_fill (cr);
  }
  cairo_restore (cr);
  g_object_unref (layout);

  texture = toTexture (surface, bounds.width (), bounds.height ());
  cairo_destroy (cr);
  cairo_surface_destroy (surface);
}

void
SearchBox::draw (const GLMatrix &transform, float opacity) const
{
  if (texture.empty () || opacity <= 0)
    return;

  TextureBlend blend;
  drawTexture (transform, texture, RectF (bounds.x (), bounds.y (), bounds.width (), bounds.height ()),
               bounds.width (), bounds.height (), opacity);
}

}
