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
  "attribute vec2 texCoord1;\n"
  "varying vec2 uv;\n"
  "varying vec2 behindUv;\n"
  "void main ()\n"
  "{\n"
  "  uv = texCoord0;\n"
  "  behindUv = texCoord1;\n"
  "  gl_Position = projection * modelview * position;\n"
  "}\n";

/* Enlarge with hardware bilinear filtering. For reductions use an area
 * (box) filter: each pixel is the average of the texels under it,
 * weighted by how much of each it covers. Unlike sampling with bilinear
 * filtering or mipmaps, this adds no blur of its own. If an axis spans
 * more than 16 texels (including partial ones), sample the centers of 16
 * equal slices across it instead. The other axis can still be exact.
 *
 * With `behind` set, texture1 is put behind the window's frame (`frame`, in
 * texels), where the window draws anything, as blur would put the blurred
 * screen there. */
const char *FRAGMENT =
  "#ifdef GL_ES\n"
  "precision highp float;\n"
  "#endif\n"
  "uniform sampler2D texture0;\n"
  "uniform sampler2D texture1;\n"
  "uniform vec2 size;\n"
  "uniform vec2 footprint;\n"
  "uniform float alpha;\n"
  "uniform float behind;\n"
  "uniform vec4 frame;\n"
  "varying vec2 uv;\n"
  "varying vec2 behindUv;\n"
  "vec4 filteredColor ()\n"
  "{\n"
  "  if (max (footprint.x, footprint.y) <= 1.0)\n"
  "    return texture2D (texture0, uv);\n"
  "  vec2 lo = uv * size - footprint * 0.5;\n"
  "  vec2 hi = lo + footprint;\n"
  "  vec2 first = floor (lo);\n"
  "  vec2 stride = vec2 (1.0);\n"
  "  if (hi.x - first.x > 16.0)\n"
  "  {\n"
  "    first.x = lo.x;\n"
  "    stride.x = footprint.x / 16.0;\n"
  "  }\n"
  "  if (hi.y - first.y > 16.0)\n"
  "  {\n"
  "    first.y = lo.y;\n"
  "    stride.y = footprint.y / 16.0;\n"
  "  }\n"
  "  vec4 sum = vec4 (0.0);\n"
  "  float total = 0.0;\n"
  "  for (int j = 0; j < 16; j++)\n"
  "  {\n"
  "    float y = first.y + float (j) * stride.y;\n"
  "    if (y >= hi.y)\n"
  "      break;\n"
  "    float wy = min (hi.y, y + stride.y) - max (lo.y, y);\n"
  "    for (int i = 0; i < 16; i++)\n"
  "    {\n"
  "      float x = first.x + float (i) * stride.x;\n"
  "      if (x >= hi.x)\n"
  "        break;\n"
  "      float w = (min (hi.x, x + stride.x) - max (lo.x, x)) * wy;\n"
  "      sum += texture2D (texture0, (vec2 (x, y) + stride * 0.5) / size) * w;\n"
  "      total += w;\n"
  "    }\n"
  "  }\n"
  "  return sum / max (total, 1e-6);\n"
  "}\n"
  "void main ()\n"
  "{\n"
  "  vec4 color = filteredColor ();\n"
  "  vec2 at = uv * size;\n"
  "  if (behind > 0.5 && color.a > 0.004 &&\n"
  "      all (greaterThanEqual (at, frame.xy)) && all (lessThan (at, frame.zw)))\n"
  "    color += (1.0 - color.a) * vec4 (texture2D (texture1, behindUv).rgb, 1.0);\n"
  "  gl_FragColor = color * alpha;\n"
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

void
Offscreen::release ()
{
  fbo.reset ();
  width = height = 0;
}

CompRect
Offscreen::captureRect (CompWindow *w)
{
  CompRect r = w->outputRect ();
  return CompRect (r.x () - MARGIN, r.y () - MARGIN,
                   r.width () + 2 * MARGIN, r.height () + 2 * MARGIN);
}

bool
Offscreen::paint (CompWindow *w, bool stale, const GLMatrix &transform,
                  const CompRect &dest, float opacity, const Behind *behind)
{
  if (!GL::fboSupported || !program () || !update (w, stale))
    return false;
  draw (w, transform, dest, opacity, behind);
  return true;
}

bool
Offscreen::update (CompWindow *w, bool stale)
{
  CompRect capture = captureRect (w);
  bool resized = capture.width () != width || capture.height () != height;
  /* A missing framebuffer at a known size means capture failed. Retry
   * on resize or when release () clears the size at the end of the session. */
  if (!resized && (!fbo || !stale))
    return !!fbo;
  StateSaver state;

  if (resized)
  {
    width = capture.width ();
    height = capture.height ();
    fbo.reset (new GLFramebufferObject);
    bool ok = fbo->allocate (CompSize (width, height));
    if (ok)
    {
      GLFramebufferObject *old = fbo->bind ();
      ok = fbo->checkStatus () && fbo->tex ()->target () == GL_TEXTURE_2D;
      GLFramebufferObject::rebind (old);
    }
    if (!ok)
    {
      compLogMessage ("vista", CompLogLevelWarn,
                      "couldn't create a %dx%d window framebuffer; drawing "
                      "this window directly", width, height);
      fbo.reset ();
      return false;
    }
    glBindTexture (GL_TEXTURE_2D, fbo->tex ()->name ());
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture (GL_TEXTURE_2D, 0);
  }

  /* Bound through compiz, so plugins that bind framebuffers of their own
   * while the window draws (blur does) put this one back afterwards. */
  GLFramebufferObject *old = fbo->bind ();
  GLint ours, bound;
  glGetIntegerv (GL::DRAW_FRAMEBUFFER_BINDING, &ours);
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
  /* Drawn transformed, the window and its decoration ignore the region, so
   * an empty one draws them whole. Blur, though, skips an empty region:
   * there's nothing behind the window here for it to blur, and it would
   * copy the screen from the wrong place to try. */
  gw->glDraw (transform, attrib, CompRegion (),
              PAINT_WINDOW_TRANSFORMED_MASK | PAINT_WINDOW_TRANSLUCENT_MASK);

  glGetIntegerv (GL::DRAW_FRAMEBUFFER_BINDING, &bound);
  GLFramebufferObject::rebind (old);
  if (bound != ours)
  {
    compLogMessage ("vista", CompLogLevelWarn,
                    "the framebuffer changed while a window was drawn "
                    "offscreen; drawing this window directly");
    fbo.reset ();
    return false;
  }
  return true;
}

void
Offscreen::draw (CompWindow *w, const GLMatrix &transform, const CompRect &dest,
                 float opacity, const Behind *behind)
{
  GLProgram *p = program ();
  if (opacity <= 0 || dest.isEmpty ())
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
  stream->addUniform ("behind", behind ? 1.0f : 0.0f);
  if (behind)
  {
    /* Where the corners land in what goes behind. */
    const CompRect &a = behind->area;
    float u1 = (float) (dest.x1 () - a.x1 ()) / a.width ();
    float u2 = (float) (dest.x2 () - a.x1 ()) / a.width ();
    float v1 = (float) (dest.y1 () - a.y1 ()) / a.height ();
    float v2 = (float) (dest.y2 () - a.y1 ()) / a.height ();
    GLfloat behindCoords[] = { u1, v1, u1, v2, u2, v1, u2, v2 };
    stream->addTexCoords (1, 4, behindCoords);

    /* The frame in texels, counted from the texture's bottom row. */
    CompRect capture = captureRect (w);
    CompRect frame = w->borderRect ();
    stream->addUniform4f ("frame", frame.x1 () - capture.x1 (),
                          capture.y2 () - frame.y2 (),
                          frame.x2 () - capture.x1 (),
                          capture.y2 () - frame.y1 ());
  }
  if (stream->end ())
  {
    TextureBlend blend;
    if (behind)
    {
      GL::activeTexture (GL_TEXTURE1);
      glBindTexture (GL_TEXTURE_2D, behind->texture);
    }
    GL::activeTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, fbo->tex ()->name ());
    stream->render (transform);
    glBindTexture (GL_TEXTURE_2D, 0);
    if (behind)
    {
      GL::activeTexture (GL_TEXTURE1);
      glBindTexture (GL_TEXTURE_2D, 0);
      GL::activeTexture (GL_TEXTURE0);
    }
  }
  stream->setProgram (NULL);
}

}
