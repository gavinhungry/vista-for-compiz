#include "offscreen.h"

#include <memory>

#include <composite/composite.h>
#include <core/output.h>
#include <core/screen.h>

#include "glstate.h"

namespace vista
{

namespace
{

/* Transparent pixels around the capture, so the filter never reads past the
 * window's edge into the clamped edge pixels. */
const int MARGIN = 2;

const char *VERTEX =
  "#ifdef GL_ES\n"
  "precision mediump float;\n"
  "#endif\n"
  "uniform mat4 modelview;\n"
  "uniform mat4 projection;\n"
  "attribute vec4 position;\n"
  "attribute vec2 texCoord0;\n"
  "varying vec2 uv;\n"
  "void main ()\n"
  "{\n"
  "  uv = texCoord0;\n"
  "  gl_Position = projection * modelview * position;\n"
  "}\n";

/* An area (box) filter: each pixel is the average of the texels under it,
 * weighted by how much of each it covers. Unlike sampling with bilinear
 * filtering or mipmaps, this adds no blur of its own. */
const char *FRAGMENT =
  "#ifdef GL_ES\n"
  "precision highp float;\n"
  "#endif\n"
  "uniform sampler2D texture0;\n"
  "uniform vec2 size;\n"
  "uniform vec2 footprint;\n"
  "uniform float alpha;\n"
  "varying vec2 uv;\n"
  "void main ()\n"
  "{\n"
  "  vec2 lo = uv * size - footprint * 0.5;\n"
  "  vec2 hi = lo + footprint;\n"
  "  vec4 sum = vec4 (0.0);\n"
  "  float total = 0.0;\n"
  "  for (int j = 0; j < 16; j++)\n"
  "  {\n"
  "    float y = floor (lo.y) + float (j);\n"
  "    if (y >= hi.y)\n"
  "      break;\n"
  "    float wy = min (hi.y, y + 1.0) - max (lo.y, y);\n"
  "    for (int i = 0; i < 16; i++)\n"
  "    {\n"
  "      float x = floor (lo.x) + float (i);\n"
  "      if (x >= hi.x)\n"
  "        break;\n"
  "      float w = (min (hi.x, x + 1.0) - max (lo.x, x)) * wy;\n"
  "      sum += texture2D (texture0, (vec2 (x, y) + 0.5) / size) * w;\n"
  "      total += w;\n"
  "    }\n"
  "  }\n"
  "  gl_FragColor = sum / max (total, 1e-6) * alpha;\n"
  "}\n";

GLProgram *
program ()
{
  static std::unique_ptr<GLProgram> p;
  static bool tried = false;
  if (!tried)
  {
    tried = true;
    p.reset (new GLProgram (VERTEX, FRAGMENT));
    if (!p->valid ())
    {
      compLogMessage ("vista", CompLogLevelWarn, "couldn't compile the window shader");
      p.reset ();
    }
  }
  return p.get ();
}

}

Offscreen::~Offscreen ()
{
  release ();
}

void
Offscreen::release ()
{
  if (fbo)
    (*GL::deleteFramebuffers) (1, &fbo);
  if (tex)
    glDeleteTextures (1, &tex);
  fbo = tex = 0;
  width = height = 0;
}

CompRect
Offscreen::captureRect (CompWindow *w)
{
  CompRect r = w->outputRect ();
  return CompRect (r.x () - MARGIN, r.y () - MARGIN,
                   r.width () + 2 * MARGIN, r.height () + 2 * MARGIN);
}

void
Offscreen::update (CompWindow *w, bool stale)
{
  CompRect capture = captureRect (w);
  StateSaver state;

  if (!fbo || capture.width () != width || capture.height () != height)
  {
    release ();
    width = capture.width ();
    height = capture.height ();
    glGenTextures (1, &tex);
    glBindTexture (GL_TEXTURE_2D, tex);
    glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                  GL_UNSIGNED_BYTE, NULL);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture (GL_TEXTURE_2D, 0);

    (*GL::genFramebuffers) (1, &fbo);
    (*GL::bindFramebuffer) (GL::FRAMEBUFFER, fbo);
    (*GL::framebufferTexture2D) (GL::FRAMEBUFFER, GL::COLOR_ATTACHMENT0,
                                 GL_TEXTURE_2D, tex, 0);
    if ((*GL::checkFramebufferStatus) (GL::FRAMEBUFFER) != GL::FRAMEBUFFER_COMPLETE)
    {
      compLogMessage ("vista", CompLogLevelWarn, "couldn't create a window framebuffer");
      release ();
      return;
    }
    stale = true;
  }
  if (!stale)
    return;

  (*GL::bindFramebuffer) (GL::FRAMEBUFFER, fbo);
  glViewport (0, 0, width, height);
  glClearColor (0, 0, 0, 0);
  glClear (GL_COLOR_BUFFER_BIT);

  /* Screen space for an "output" covering just the capture, so the window
   * draws exactly as it would on screen, filling the texture. */
  CompOutput target;
  target.setGeometry (capture.x (), capture.y (), width, height);
  GLMatrix transform;
  transform.toScreenSpace (&target, -DEFAULT_Z_CAMERA);

  GLWindow *gw = GLWindow::get (w);
  GLWindowPaintAttrib attrib (gw->paintAttrib ());
  attrib.opacity = OPAQUE;
  attrib.brightness = BRIGHT;
  attrib.saturation = COLOR;
  gw->glDraw (transform, attrib, CompRegion::infinite (),
              PAINT_WINDOW_TRANSFORMED_MASK | PAINT_WINDOW_TRANSLUCENT_MASK);
}

void
Offscreen::draw (const GLMatrix &transform, const CompRect &dest, float opacity)
{
  GLProgram *p = program ();
  if (!fbo || !p || opacity <= 0 || dest.isEmpty ())
    return;

  GLfloat vertices[] = {
    (float) dest.x1 (), (float) dest.y1 (), 0,
    (float) dest.x1 (), (float) dest.y2 (), 0,
    (float) dest.x2 (), (float) dest.y1 (), 0,
    (float) dest.x2 (), (float) dest.y2 (), 0,
  };
  /* The texture's top row is the window's top. */
  GLfloat coords[] = { 0, 1, 0, 0, 1, 1, 1, 0 };

  GLVertexBuffer *stream = GLVertexBuffer::streamingBuffer ();
  stream->begin (GL_TRIANGLE_STRIP);
  stream->setProgram (p);
  stream->addVertices (4, vertices);
  stream->addTexCoords (0, 4, coords);
  stream->addUniform2f ("size", width, height);
  stream->addUniform2f ("footprint", (float) width / dest.width (),
                        (float) height / dest.height ());
  stream->addUniform ("alpha", opacity);
  if (stream->end ())
  {
    GLint src, dst;
    glGetIntegerv (GL_BLEND_SRC, &src);
    glGetIntegerv (GL_BLEND_DST, &dst);
    glEnable (GL_BLEND);
    glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    GL::activeTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, tex);
    stream->render (transform);
    glBindTexture (GL_TEXTURE_2D, 0);
    glBlendFunc (src, dst);
    glDisable (GL_BLEND);
  }
  stream->setProgram (NULL);
}

}
