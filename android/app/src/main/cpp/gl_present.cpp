#include "gl_present.h"
#include <android/data_space.h>
#include <dlfcn.h>
#include <cstring>
#include <android/log.h>

#define GLOG(...) __android_log_print(ANDROID_LOG_INFO, "ebthor", __VA_ARGS__)

namespace {

const char* kVert = R"(#version 300 es
void main() {
  // one triangle covering the whole viewport
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
})";

// Pixels are 0x00RRGGBB words, so in memory B,G,R,X: read them back with .bgr.
// Sub-pixel scrolling: scenery is sampled `shift` screen pixels further on; pixels
// tagged in the mask (text windows, party sprites) stay put, and where the shifted
// sample lands on a tagged pixel the unshifted scenery stands in.
const char* kFrag = R"(#version 300 es
precision highp float;
precision highp int;
uniform sampler2D img;
uniform sampler2D mask;
uniform int scale;
uniform ivec2 shift;
uniform ivec2 size;
uniform int useMask;
uniform ivec2 origin;
out vec4 color;
void main() {
  ivec2 op = ivec2(gl_FragCoord.xy);
  op.y = size.y * scale - 1 - op.y;
  op -= origin;
  if (any(lessThan(op, ivec2(0))) || any(greaterThanEqual(op, size * scale))) { color = vec4(0.0, 0.0, 0.0, 1.0); return; }
  ivec2 f = op / scale;
  vec3 c = texelFetch(img, f, 0).bgr;
  if (useMask == 1) {
    ivec2 s = clamp((op + shift + scale * 64) / scale - 64, ivec2(0), size - 1);   // floor division, any sign
    if (texelFetch(mask, f, 0).r == 0.0 && texelFetch(mask, s, 0).r == 0.0) c = texelFetch(img, s, 0).bgr;
  }
  color = vec4(c, 1.0);
})";

GLuint compile(GLenum type, const char* src) {
  GLuint s = glCreateShader(type);
  glShaderSource(s, 1, &src, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[512] = {};
    glGetShaderInfoLog(s, sizeof log, nullptr, log);
    GLOG("gl: shader error: %s", log);
    glDeleteShader(s);
    return 0;
  }
  return s;
}

}  // namespace

// Both Thor panels run in the Display P3 colour mode. A picture with no colour space set
// was shown unconverted while the display hardware combined the screen, but converted as
// sRGB on frames the GPU combined instead (which comes and goes with the game's motion):
// those frames came out lighter and greener, a flicker. Naming the colour space the
// picture is already shown in makes every frame the same, with the colours unchanged.
void tagColourSpace(ANativeWindow* win) {
  // Android 9 and later (looked up when running, so the app still starts on Android 8)
  using SetDataSpace = int32_t (*)(ANativeWindow*, int32_t);
  static auto set = (SetDataSpace)dlsym(RTLD_DEFAULT, "ANativeWindow_setBuffersDataSpace");
  if (set && win) set(win, ADATASPACE_DISPLAY_P3);
}

bool GlPresenter::init() {
  dpy_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  if (dpy_ == EGL_NO_DISPLAY || !eglInitialize(dpy_, nullptr, nullptr)) return false;
  const EGLint attrs[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
                          EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
  EGLint n = 0;
  if (!eglChooseConfig(dpy_, attrs, &cfg_, 1, &n) || n < 1) return false;
  eglGetConfigAttrib(dpy_, cfg_, EGL_NATIVE_VISUAL_ID, &visual_);
  const EGLint ctxAttrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  ctx_ = eglCreateContext(dpy_, cfg_, EGL_NO_CONTEXT, ctxAttrs);
  if (ctx_ == EGL_NO_CONTEXT) return false;
  GLOG("gl: ready (visual %d)", visual_);
  return true;
}

bool GlPresenter::program() {
  if (prog_) return true;
  GLuint v = compile(GL_VERTEX_SHADER, kVert), f = compile(GL_FRAGMENT_SHADER, kFrag);
  if (!v || !f) return false;
  prog_ = glCreateProgram();
  glAttachShader(prog_, v);
  glAttachShader(prog_, f);
  glLinkProgram(prog_);
  glDeleteShader(v);
  glDeleteShader(f);
  GLint ok = 0;
  glGetProgramiv(prog_, GL_LINK_STATUS, &ok);
  if (!ok) { GLOG("gl: link failed"); glDeleteProgram(prog_); prog_ = 0; return false; }
  uScale_ = glGetUniformLocation(prog_, "scale");
  uShift_ = glGetUniformLocation(prog_, "shift");
  uSize_ = glGetUniformLocation(prog_, "size");
  uUseMask_ = glGetUniformLocation(prog_, "useMask");
  uImg_ = glGetUniformLocation(prog_, "img");
  uMask_ = glGetUniformLocation(prog_, "mask");
  uOrigin_ = glGetUniformLocation(prog_, "origin");
  return true;
}

void GlPresenter::dropSurface(int which) {
  if (surf_[which] != EGL_NO_SURFACE) {
    eglMakeCurrent(dpy_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(dpy_, surf_[which]);
  }
  surf_[which] = EGL_NO_SURFACE;
  surfWin_[which] = nullptr;
  noWait_[which] = false;
}

bool GlPresenter::present(int which, ANativeWindow* win, const uint32_t* px, int w, int h, int scale,
                          const uint8_t* fixed, int shiftX, int shiftY, int originX, int originY) {
  if (failed_) return false;
  if (ctx_ == EGL_NO_CONTEXT && !init()) { failed_ = true; GLOG("gl: unavailable, using CPU copy"); return false; }
  if (surfWin_[which] != win) dropSurface(which);
  if (!win) return true;
  if (win == badWin_[which]) return false;
  if (surf_[which] == EGL_NO_SURFACE) {
    // A whole-number multiple of the frame; the compositor fits it to the panel.
    ANativeWindow_setBuffersGeometry(win, w * scale, h * scale, visual_);
    // Display P3 as is (see tagColourSpace) when EGL offers it; EGL sets the window's
    // colour space from this, and would otherwise reset it to none.
    const char* ext = eglQueryString(dpy_, EGL_EXTENSIONS);
    bool p3 = ext && strstr(ext, "EGL_EXT_gl_colorspace_display_p3_passthrough");
    const EGLint p3Attrs[] = {0x309D /* EGL_GL_COLORSPACE_KHR */, 0x3490 /* ..._DISPLAY_P3_PASSTHROUGH_EXT */, EGL_NONE};
    surf_[which] = eglCreateWindowSurface(dpy_, cfg_, win, p3 ? p3Attrs : nullptr);
    if (surf_[which] == EGL_NO_SURFACE && p3) surf_[which] = eglCreateWindowSurface(dpy_, cfg_, win, nullptr);
    GLOG("gl: screen %d surface, Display P3 %s", which, p3 ? "through EGL" : "set on the window");
    if (surf_[which] == EGL_NO_SURFACE) {
      GLOG("gl: no surface for screen %d (0x%x), using CPU copy", which, eglGetError());
      badWin_[which] = win;
      return false;
    }
    tagColourSpace(win);   // after the surface: creating it sets the colour space itself
    surfWin_[which] = win;
  }
  if (!eglMakeCurrent(dpy_, surf_[which], surf_[which], ctx_)) { dropSurface(which); badWin_[which] = win; return false; }
  if (!noWait_[which]) {
    // Hand frames off without waiting for a free buffer: each frame is already posted at
    // the display's refresh, and the compositor shows the newest one. Waiting instead let
    // the queue fall a whole refresh behind and stay there.
    eglSwapInterval(dpy_, 0);
    noWait_[which] = true;
  }
  if (!program()) { failed_ = true; dropSurface(which); return false; }

  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (!tex_[which]) {
    glGenTextures(1, &tex_[which]);
    glGenTextures(1, &mask_[which]);
  }
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, tex_[which]);
  if (texW_[which] != w || texH_[which] != h) {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    texW_[which] = w; texH_[which] = h;
  } else {
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
  }
  bool useMask = fixed && (shiftX || shiftY);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, mask_[which]);
  if (useMask) {
    if (maskW_[which] != w || maskH_[which] != h) {
      glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, fixed);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      maskW_[which] = w; maskH_[which] = h;
    } else {
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, fixed);
    }
  }
  glViewport(0, 0, w * scale, h * scale);
  glUseProgram(prog_);
  glUniform1i(uImg_, 0);
  glUniform1i(uMask_, 1);
  glUniform1i(uScale_, scale);
  glUniform2i(uShift_, shiftX, shiftY);
  glUniform2i(uSize_, w, h);
  glUniform1i(uUseMask_, useMask ? 1 : 0);
  glUniform2i(uOrigin_, originX, originY);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  if (!eglSwapBuffers(dpy_, surf_[which])) {
    GLOG("gl: swap failed on screen %d (0x%x)", which, eglGetError());
    dropSurface(which);
  }
  return true;
}

void GlPresenter::shutdown() {
  if (dpy_ == EGL_NO_DISPLAY) return;
  dropSurface(0);
  dropSurface(1);
  if (ctx_ != EGL_NO_CONTEXT) eglDestroyContext(dpy_, ctx_);
  ctx_ = EGL_NO_CONTEXT;
  eglTerminate(dpy_);
  dpy_ = EGL_NO_DISPLAY;
  prog_ = 0;
  for (int i = 0; i < 2; i++) tex_[i] = mask_[i] = 0, texW_[i] = texH_[i] = maskW_[i] = maskH_[i] = 0;
}
