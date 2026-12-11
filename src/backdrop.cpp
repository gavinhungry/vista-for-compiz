#include "backdrop.h"

#include <cmath>
#include <iomanip>
#include <sstream>
#include <vector>

#include <X11/Xatom.h>

#include <core/screen.h>
#include <core/window.h>

namespace vista
{

namespace
{

/* How much the wallpaper is darkened, 0..1. */
const float DIM = 0.4f;
/* Blur standard deviation, in screen pixels. */
const float BLUR = 30;
/* The blur works on a copy this many times smaller in each direction,
 * which is plenty for a blur this wide. */
const int DOWNSAMPLE = 4;

const char *PASS_VERTEX =
  "#ifdef GL_ES\n"
  "precision mediump float;\n"
  "#endif\n"
  "attribute vec4 position;\n"
  "attribute vec2 texCoord0;\n"
  "varying vec2 uv;\n"
  "void main ()\n"
  "{\n"
  "  uv = texCoord0;\n"
  "  gl_Position = vec4 (position.xy, 0.0, 1.0);\n"
  "}\n";

/* Averages the 4x4 source pixels around each target pixel, with four
 * bilinear samples. */
const char *DOWNSAMPLE_FRAGMENT =
  "#ifdef GL_ES\n"
  "precision mediump float;\n"
  "#endif\n"
  "uniform sampler2D texture0;\n"
  "uniform vec2 texel;\n"
  "varying vec2 uv;\n"
  "void main ()\n"
  "{\n"
  "  vec4 sum = texture2D (texture0, uv + vec2 (-texel.x, -texel.y));\n"
  "  sum += texture2D (texture0, uv + vec2 (texel.x, -texel.y));\n"
  "  sum += texture2D (texture0, uv + vec2 (-texel.x, texel.y));\n"
  "  sum += texture2D (texture0, uv + vec2 (texel.x, texel.y));\n"
  "  gl_FragColor = vec4 (sum.rgb * 0.25, 1.0);\n"
  "}\n";

const char *SHOW_VERTEX =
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

const char *SHOW_FRAGMENT =
  "#ifdef GL_ES\n"
  "precision mediump float;\n"
  "#endif\n"
  "uniform sampler2D texture0;\n"
  "uniform float alpha;\n"
  "varying vec2 uv;\n"
  "void main ()\n"
  "{\n"
  "  gl_FragColor = texture2D (texture0, uv) * alpha;\n"
  "}\n";

/* A one-dimensional Gaussian blur along `direction`, scaled by `tint`. Pairs of
 * taps are merged into one bilinear sample between them. */
std::string
blurFragment (float sigma)
{
  int radius = std::ceil (sigma * 3);
  std::vector<double> weights (radius + 1);
  double total = 0;
  for (int i = 0; i <= radius; i++)
  {
    weights[i] = std::exp (-(double) i * i / (2 * sigma * sigma));
    total += i ? 2 * weights[i] : weights[i];
  }

  std::ostringstream s;
  /* GLSL needs a decimal point, even on whole numbers. */
  s << std::fixed << std::setprecision (8);
  s << "#ifdef GL_ES\n"
       "precision mediump float;\n"
       "#endif\n"
       "uniform sampler2D texture0;\n"
       "uniform vec2 direction;\n"
       "uniform vec4 tint;\n"
       "varying vec2 uv;\n"
       "void main ()\n"
       "{\n"
       "  vec4 sum = texture2D (texture0, uv) * "
    << weights[0] / total << ";\n";
  for (int i = 1; i <= radius; i += 2)
  {
    double w1 = weights[i];
    double w2 = i + 1 <= radius ? weights[i + 1] : 0;
    double w = w1 + w2;
    double offset = (i * w1 + (i + 1) * w2) / w;
    s << "  sum += (texture2D (texture0, uv + direction * " << offset
      << ") + texture2D (texture0, uv - direction * " << offset << ")) * "
      << w / total << ";\n";
  }
  s << "  gl_FragColor = sum * tint;\n"
       "}\n";
  return s.str ();
}

/* The root window's background pixmap, as set by most wallpaper tools. */
Pixmap
rootPixmap (Display *dpy, Window root)
{
  const char *names[] = { "_XROOTPMAP_ID", "ESETROOT_PMAP_ID" };
  for (const char *name : names)
  {
    Atom type;
    int format;
    unsigned long n, after;
    unsigned char *data = NULL;
    Atom atom = XInternAtom (dpy, name, False);
    if (XGetWindowProperty (dpy, root, atom, 0, 1, False, XA_PIXMAP, &type,
                            &format, &n, &after, &data) == Success && data)
    {
      Pixmap p = (type == XA_PIXMAP && format == 32 && n == 1)
        ? *reinterpret_cast<unsigned long *> (data) : None;
      XFree (data);
      if (p)
        return p;
    }
  }
  return None;
}

/* Saves the GL state the passes change, and puts it back. */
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

void
addQuad (GLVertexBuffer *stream, float x1, float y1, float x2, float y2,
         float u1, float v1, float u2, float v2)
{
  GLfloat vertices[] = { x1, y1, 0, x1, y2, 0, x2, y1, 0, x2, y2, 0 };
  GLfloat coords[] = { u1, v1, u1, v2, u2, v1, u2, v2 };
  stream->addVertices (4, vertices);
  stream->addTexCoords (0, 4, coords);
}

}

Backdrop::Backdrop () :
  ready (false),
  failed (false)
{
}

Backdrop::~Backdrop ()
{
  freeTarget (a);
  freeTarget (b);
}

bool
Backdrop::ensurePrograms ()
{
  if (failed)
    return false;
  if (show)
    return true;

  downsample.reset (new GLProgram (PASS_VERTEX, DOWNSAMPLE_FRAGMENT));
  blur.reset (new GLProgram (PASS_VERTEX, blurFragment (BLUR / DOWNSAMPLE)));
  show.reset (new GLProgram (SHOW_VERTEX, SHOW_FRAGMENT));
  if (!downsample->valid () || !blur->valid () || !show->valid ())
  {
    compLogMessage ("vista", CompLogLevelWarn, "couldn't compile the backdrop shaders");
    failed = true;
    show.reset ();
    return false;
  }
  return true;
}

bool
Backdrop::ensureTarget (Target &t, int width, int height)
{
  if (t.fbo && t.width == width && t.height == height)
    return true;
  freeTarget (t);

  glGenTextures (1, &t.tex);
  glBindTexture (GL_TEXTURE_2D, t.tex);
  glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                GL_UNSIGNED_BYTE, NULL);
  glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture (GL_TEXTURE_2D, 0);

  (*GL::genFramebuffers) (1, &t.fbo);
  (*GL::bindFramebuffer) (GL::FRAMEBUFFER, t.fbo);
  (*GL::framebufferTexture2D) (GL::FRAMEBUFFER, GL::COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, t.tex, 0);
  t.width = width;
  t.height = height;
  if ((*GL::checkFramebufferStatus) (GL::FRAMEBUFFER) != GL::FRAMEBUFFER_COMPLETE)
  {
    compLogMessage ("vista", CompLogLevelWarn, "couldn't create the backdrop framebuffer");
    freeTarget (t);
    return false;
  }
  return true;
}

void
Backdrop::freeTarget (Target &t)
{
  if (t.fbo)
    (*GL::deleteFramebuffers) (1, &t.fbo);
  if (t.tex)
    glDeleteTextures (1, &t.tex);
  t = Target ();
}

void
Backdrop::update (const CompRect &output)
{
  ready = false;
  if (!GL::fboSupported || !ensurePrograms ())
    return;

  StateSaver state;
  int width = std::max (output.width () / DOWNSAMPLE, 1);
  int height = std::max (output.height () / DOWNSAMPLE, 1);
  if (!ensureTarget (a, width, height) || !ensureTarget (b, width, height))
    return;

  (*GL::bindFramebuffer) (GL::FRAMEBUFFER, a.fbo);
  glViewport (0, 0, width, height);
  glClearColor (0.08f, 0.08f, 0.1f, 1);
  glClear (GL_COLOR_BUFFER_BIT);

  /* The root background, then any desktop windows over it. */
  Pixmap pixmap = rootPixmap (screen->dpy (), screen->root ());
  if (pixmap)
  {
    Window root;
    int x, y;
    unsigned int pw, ph, border, depth;
    if (XGetGeometry (screen->dpy (), pixmap, &root, &x, &y, &pw, &ph, &border, &depth))
    {
      GLTexture::List textures = GLTexture::bindPixmapToTexture (pixmap, pw, ph, depth);
      for (GLTexture *tex : textures)
        drawSource (tex, CompRect (0, 0, pw, ph), output);
    }
  }
  for (CompWindow *w : screen->windows ())
  {
    if (!(w->type () & CompWindowTypeDesktopMask) || !w->isViewable ())
      continue;
    GLWindow *gw = GLWindow::get (w);
    if (gw->textures ().empty () && !gw->bind ())
      continue;
    for (GLTexture *tex : gw->textures ())
      drawSource (tex, w->geometry (), output);
  }

  blurPass (a, b, 1, 0);
  blurPass (b, a, 0, 1);
  ready = true;
}

void
Backdrop::drawSource (GLTexture *tex, const CompRect &rect, const CompRect &output)
{
  if (tex->target () != GL_TEXTURE_2D)
    return;
  CompRect r = rect & output;
  if (r.isEmpty ())
    return;

  const GLTexture::Matrix &m = tex->matrix ();
  float x1 = (r.x1 () - output.x1 ()) / (float) output.width () * 2 - 1;
  float x2 = (r.x2 () - output.x1 ()) / (float) output.width () * 2 - 1;
  /* Top of the output at the start of the texture, so it reads top down. */
  float y1 = (r.y1 () - output.y1 ()) / (float) output.height () * 2 - 1;
  float y2 = (r.y2 () - output.y1 ()) / (float) output.height () * 2 - 1;

  GLVertexBuffer *stream = GLVertexBuffer::streamingBuffer ();
  stream->begin (GL_TRIANGLE_STRIP);
  stream->setProgram (downsample.get ());
  addQuad (stream, x1, y1, x2, y2,
           COMP_TEX_COORD_X (m, r.x1 ()), COMP_TEX_COORD_Y (m, r.y1 ()),
           COMP_TEX_COORD_X (m, r.x2 ()), COMP_TEX_COORD_Y (m, r.y2 ()));
  stream->addUniform2f ("texel", std::fabs (m.xx), std::fabs (m.yy));
  if (stream->end ())
  {
    GL::activeTexture (GL_TEXTURE0);
    tex->enable (GLTexture::Good);
    stream->render ();
    tex->disable ();
  }
  stream->setProgram (NULL);
}

void
Backdrop::blurPass (const Target &from, const Target &to, float dx, float dy)
{
  (*GL::bindFramebuffer) (GL::FRAMEBUFFER, to.fbo);
  glViewport (0, 0, to.width, to.height);

  /* Dim on the last pass. */
  float tint = dy ? 1 - DIM : 1;
  GLVertexBuffer *stream = GLVertexBuffer::streamingBuffer ();
  stream->begin (GL_TRIANGLE_STRIP);
  stream->setProgram (blur.get ());
  addQuad (stream, -1, -1, 1, 1, 0, 0, 1, 1);
  stream->addUniform2f ("direction", dx / from.width, dy / from.height);
  stream->addUniform4f ("tint", tint, tint, tint, 1);
  if (stream->end ())
  {
    GL::activeTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, from.tex);
    stream->render ();
    glBindTexture (GL_TEXTURE_2D, 0);
  }
  stream->setProgram (NULL);
}

void
Backdrop::draw (const GLMatrix &transform, const CompRect &dest, float opacity)
{
  if (!ready || opacity <= 0)
    return;

  GLVertexBuffer *stream = GLVertexBuffer::streamingBuffer ();
  stream->begin (GL_TRIANGLE_STRIP);
  stream->setProgram (show.get ());
  addQuad (stream, dest.x1 (), dest.y1 (), dest.x2 (), dest.y2 (), 0, 0, 1, 1);
  stream->addUniform ("alpha", opacity);
  if (stream->end ())
  {
    glEnable (GL_BLEND);
    GL::activeTexture (GL_TEXTURE0);
    glBindTexture (GL_TEXTURE_2D, a.tex);
    stream->render (transform);
    glBindTexture (GL_TEXTURE_2D, 0);
    glDisable (GL_BLEND);
  }
  stream->setProgram (NULL);
}

}
