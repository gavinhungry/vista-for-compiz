#ifndef VISTA_GEOMETRY_H
#define VISTA_GEOMETRY_H

#include <algorithm>

namespace vista
{

struct Rect
{
  int left = 0, top = 0, right = 0, bottom = 0;

  int width () const { return right - left; }
  int height () const { return bottom - top; }

  bool operator== (const Rect &o) const
  {
    return left == o.left && top == o.top && right == o.right && bottom == o.bottom;
  }
};

struct RectF
{
  float x = 0, y = 0, width = 0, height = 0;

  RectF () {}
  RectF (float x, float y, float width, float height) :
    x (x), y (y), width (width), height (height) {}
  explicit RectF (const Rect &r) :
    x (r.left), y (r.top), width (r.width ()), height (r.height ()) {}

  float centreX () const { return x + width / 2; }
  float centreY () const { return y + height / 2; }

  static RectF lerp (const RectF &a, const RectF &b, float t)
  {
    return RectF (a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                  a.width + (b.width - a.width) * t,
                  a.height + (b.height - a.height) * t);
  }

  /* Grown by `px` at each end of its longer side, keeping its aspect. */
  RectF grown (float px) const
  {
    float s = 2 * px / std::max (std::max (width, height), 1.0f);
    float dw = width * s, dh = height * s;
    return RectF (x - dw / 2, y - dh / 2, width + dw, height + dh);
  }

  bool contains (float px, float py) const
  {
    return px >= x && px < x + width && py >= y && py < y + height;
  }
};

}

#endif
