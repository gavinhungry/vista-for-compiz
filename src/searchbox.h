#ifndef VISTA_SEARCHBOX_H
#define VISTA_SEARCHBOX_H

#include <string>

#include <core/rect.h>
#include <opengl/opengl.h>

#include "search.h"

namespace vista
{

/* The filter box at the top of the overview, in the style of GNOME Shell's
 * search entry: a dark pill with a search icon, the text, and a clear
 * button while there's text. */
class SearchBox
{
  public:
    static const int WIDTH = 360;
    static const int HEIGHT = 36;

    /* Which part of the box is at a point. */
    enum class Hit
    {
      Outside,
      Text,
      Clear,
    };

    /* What it shows. */
    struct State
    {
      std::string text;
      size_t caret = 0;
      std::pair<size_t, size_t> selection;
      bool focused = false;
      bool caretOn = false;
      Hit hover = Hit::Outside;
      /* The accent colour, RGB, 0..65535. */
      unsigned short accent[3] = { 0, 0, 0 };

      bool operator== (const State &) const;
    };

    /* Puts the box at `rect`, in screen coordinates. */
    void place (const CompRect &rect);
    const CompRect &rect () const { return box; }

    Hit hit (int x, int y, const Field &field) const;
    /* The character position in `field` nearest screen x-coordinate `x`,
     * where clicking there puts the caret. */
    size_t positionAt (const Field &field, int x) const;

    /* Redraws it, if it shows something different from last time. */
    void update (const Field &field, bool focused, bool caretOn, Hit hover,
                 const unsigned short accent[3]);
    void draw (const GLMatrix &transform, float opacity) const;

  private:
    /* Where the text area starts and ends, from the box's left edge. */
    int textLeft () const;
    int textRight (bool clear) const;

    CompRect box;
    State shown;
    bool drawn = false;
    /* How far the text is scrolled left to keep the caret in view. */
    mutable double scroll = 0;
    GLTexture::List texture;
};

}

#endif
