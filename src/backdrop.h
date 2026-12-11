#ifndef VISTA_BACKDROP_H
#define VISTA_BACKDROP_H

#include <memory>

#include <core/rect.h>
#include <opengl/framebufferobject.h>
#include <opengl/opengl.h>

namespace vista
{

/* The overview's background: the wallpaper under one output, blurred and
 * dimmed, rendered once each time the overview opens. */
class Backdrop
{
  public:
    Backdrop ();

    /* Renders the desktop under `output`: the desktop window if there is
     * one, otherwise the root window's background pixmap. Needs the GL
     * context, so call it while painting. */
    void update (const CompRect &output);

    /* The blurred texture, or 0 if there isn't one. */
    GLuint texture () const { return ready && a.fbo ? a.tex () : 0; }

    /* Draws it over `dest`, in screen space. */
    void draw (const GLMatrix &transform, const CompRect &dest, float opacity);

  private:
    struct Target
    {
      std::unique_ptr<GLFramebufferObject> fbo;
      int width = 0, height = 0;
      GLuint tex () const { return fbo->tex ()->name (); }
    };

    bool ensurePrograms ();
    bool ensureTarget (Target &, int width, int height);
    void drawSource (GLTexture *, const CompRect &rect, const CompRect &output);
    void blurPass (const Target &from, const Target &to, float dx, float dy);

    std::unique_ptr<GLProgram> downsample, blur, show;
    Target a, b;
    bool ready;
    bool failed;
};

}

#endif
