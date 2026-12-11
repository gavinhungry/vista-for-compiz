#ifndef VISTA_BACKDROP_H
#define VISTA_BACKDROP_H

#include <memory>

#include <core/rect.h>
#include <opengl/opengl.h>

namespace vista
{

/* The overview's background: the wallpaper under one output, blurred and
 * dimmed, rendered once each time the overview opens. */
class Backdrop
{
  public:
    Backdrop ();
    ~Backdrop ();

    /* Renders the desktop under `output`: the desktop window if there is
     * one, otherwise the root window's background pixmap. Needs the GL
     * context, so call it while painting. */
    void update (const CompRect &output);

    /* Draws it over `dest`, in screen space. */
    void draw (const GLMatrix &transform, const CompRect &dest, float opacity);

  private:
    struct Target
    {
      GLuint fbo = 0, tex = 0;
      int width = 0, height = 0;
    };

    bool ensurePrograms ();
    bool ensureTarget (Target &, int width, int height);
    void freeTarget (Target &);
    void drawSource (GLTexture *, const CompRect &rect, const CompRect &output);
    void blurPass (const Target &from, const Target &to, float dx, float dy);

    std::unique_ptr<GLProgram> downsample, blur, show;
    Target a, b;
    bool ready;
    bool failed;
};

}

#endif
