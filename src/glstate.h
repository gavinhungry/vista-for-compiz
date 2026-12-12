#ifndef VISTA_GLSTATE_H
#define VISTA_GLSTATE_H

#include <opengl/opengl.h>

namespace vista
{

inline void
restoreSwitch (GLenum cap, GLboolean enabled)
{
  if (enabled)
    glEnable (cap);
  else
    glDisable (cap);
}

/* Blend premultiplied textures without changing the next plugin's blend
 * mode, even if it uses different factors for alpha. */
class TextureBlend
{
  public:
    TextureBlend ()
    {
      enabled = glIsEnabled (GL_BLEND);
      glGetIntegerv (GL_BLEND_SRC_RGB, &src);
      glGetIntegerv (GL_BLEND_DST_RGB, &dst);
      glGetIntegerv (GL_BLEND_SRC_ALPHA, &srcAlpha);
      glGetIntegerv (GL_BLEND_DST_ALPHA, &dstAlpha);
      glEnable (GL_BLEND);
      glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    }

    ~TextureBlend ()
    {
      glBlendFuncSeparate (src, dst, srcAlpha, dstAlpha);
      restoreSwitch (GL_BLEND, enabled);
    }

  private:
    GLboolean enabled;
    GLint src, dst, srcAlpha, dstAlpha;
};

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
      glGetFloatv (GL_COLOR_CLEAR_VALUE, clear);
      scissor = glIsEnabled (GL_SCISSOR_TEST);
      if (scissor)
        glGetIntegerv (GL_SCISSOR_BOX, box);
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
      glClearColor (clear[0], clear[1], clear[2], clear[3]);
      if (scissor)
        glScissor (box[0], box[1], box[2], box[3]);
      restoreSwitch (GL_SCISSOR_TEST, scissor);
      restoreSwitch (GL_BLEND, blend);
      restoreSwitch (GL_CULL_FACE, cull);
    }

  private:
    GLint framebuffer;
    GLint viewport[4];
    GLint box[4];
    GLfloat clear[4];
    GLboolean scissor, blend, cull;
};

}

#endif
