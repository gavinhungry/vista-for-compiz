#ifndef VISTA_GLSTATE_H
#define VISTA_GLSTATE_H

#include <opengl/opengl.h>

namespace vista
{

/* Saves the GL state that drawing offscreen changes (the framebuffer,
 * viewport and a few switches), turns the switches off, and puts it all
 * back when it goes. */
class StateSaver
{
  public:
    StateSaver ()
    {
      glGetIntegerv (GL::DRAW_FRAMEBUFFER_BINDING, &framebuffer);
      glGetIntegerv (GL_VIEWPORT, viewport);
      scissor = glIsEnabled (GL_SCISSOR_TEST);
      blend = glIsEnabled (GL_BLEND);
      cull = glIsEnabled (GL_CULL_FACE);
      glDisable (GL_SCISSOR_TEST);
      glDisable (GL_BLEND);
      glDisable (GL_CULL_FACE);
    }

    ~StateSaver ()
    {
      (*GL::bindFramebuffer) (GL::FRAMEBUFFER, framebuffer);
      glViewport (viewport[0], viewport[1], viewport[2], viewport[3]);
      if (scissor)
        glEnable (GL_SCISSOR_TEST);
      if (blend)
        glEnable (GL_BLEND);
      if (cull)
        glEnable (GL_CULL_FACE);
    }

  private:
    GLint framebuffer;
    GLint viewport[4];
    GLboolean scissor, blend, cull;
};

}

#endif
