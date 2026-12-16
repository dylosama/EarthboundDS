#include "gl_present.h"
#include "crt_shader.h"
#include <android/data_space.h>
#include <dlfcn.h>
#include <cstring>
#include <string>
#include <android/log.h>

#define GLOG(...) __android_log_print(ANDROID_LOG_INFO, "ebthor", __VA_ARGS__)

namespace {

GLuint compile(GLenum type, const char* header, const char* body) {
  std::string src = std::string(header) + body;
  const char* p = src.c_str();
  GLuint s = glCreateShader(type);
  glShaderSource(s, 1, &p, nullptr);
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

GLuint linkProgram(const char* fragBody) {
  const char* kVertHdr = "#version 300 es\n";
  const char* kFragHdr = "#version 300 es\nprecision highp float;\nprecision highp int;\n";
  GLuint v = compile(GL_VERTEX_SHADER, kVertHdr, ebt::kPresentVertBody);
  GLuint f = compile(GL_FRAGMENT_SHADER, kFragHdr, fragBody);
  if (!v || !f) {
    if (v) glDeleteShader(v);
    if (f) glDeleteShader(f);
    return 0;
  }
  GLuint prog = glCreateProgram();
  glAttachShader(prog, v);
  glAttachShader(prog, f);
  glLinkProgram(prog);
  glDeleteShader(v);
  glDeleteShader(f);
  GLint ok = 0;
  glGetProgramiv(prog, GL_LINK_STATUS, &ok);
  if (!ok) {
    GLOG("gl: link failed");
    glDeleteProgram(prog);
    return 0;
  }
  return prog;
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
  eglPresentTime_ = reinterpret_cast<EglPresentTimeFn>(eglGetProcAddress("eglPresentationTimeANDROID"));
  GLOG("gl: ready (visual %d, presentTime %s)", visual_, eglPresentTime_ ? "yes" : "no");
  return true;
}

bool GlPresenter::program() {
  if (prog_) return true;
  prog_ = linkProgram(ebt::kSharpFragBody);
  if (!prog_) return false;
  uScale_ = glGetUniformLocation(prog_, "scale");
  uShift_ = glGetUniformLocation(prog_, "shift");
  uSize_ = glGetUniformLocation(prog_, "size");
  uUseMask_ = glGetUniformLocation(prog_, "useMask");
  uImg_ = glGetUniformLocation(prog_, "img");
  uMask_ = glGetUniformLocation(prog_, "mask");
  uOrigin_ = glGetUniformLocation(prog_, "origin");
  return true;
}

bool GlPresenter::crtProgram() {
  if (crtProg_) return true;
  crtProg_ = linkProgram(ebt::kCrtFragBody);
  if (!crtProg_) return false;
  ucShift_ = glGetUniformLocation(crtProg_, "shift");
  ucSize_ = glGetUniformLocation(crtProg_, "size");
  ucOutSize_ = glGetUniformLocation(crtProg_, "outSize");
  ucUseMask_ = glGetUniformLocation(crtProg_, "useMask");
  ucImg_ = glGetUniformLocation(crtProg_, "img");
  ucMask_ = glGetUniformLocation(crtProg_, "mask");
  ucOrigin_ = glGetUniformLocation(crtProg_, "origin");
  ucVpOrigin_ = glGetUniformLocation(crtProg_, "vpOrigin");
  ucCurvature_ = glGetUniformLocation(crtProg_, "curvature");
  return true;
}

bool GlPresenter::bottomCrtProgram() {
  if (bottomCrtProg_) return true;
  bottomCrtProg_ = linkProgram(ebt::kBottomCrtFragBody);
  if (!bottomCrtProg_) return false;
  ubImg_ = glGetUniformLocation(bottomCrtProg_, "img");
  ubSize_ = glGetUniformLocation(bottomCrtProg_, "size");
  ubOutSize_ = glGetUniformLocation(bottomCrtProg_, "outSize");
  ubOrigin_ = glGetUniformLocation(bottomCrtProg_, "origin");
  ubVpOrigin_ = glGetUniformLocation(bottomCrtProg_, "vpOrigin");
  return true;
}

void GlPresenter::dropSurface(int which) {
  if (surf_[which] != EGL_NO_SURFACE) {
    eglMakeCurrent(dpy_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(dpy_, surf_[which]);
  }
  surf_[which] = EGL_NO_SURFACE;
  surfWin_[which] = nullptr;
  surfW_[which] = 0;
  surfH_[which] = 0;
  swapInt_[which] = -1;
}

bool GlPresenter::present(int which, ANativeWindow* win, const uint32_t* px, int w, int h, int scale,
                          const uint8_t* fixed, float shiftX, float shiftY, int originX, int originY,
                          int crtMode, int winW, int winH, int64_t presentNs, bool upload, int swapInterval) {
  if (failed_) return false;
  if (ctx_ == EGL_NO_CONTEXT && !init()) { failed_ = true; GLOG("gl: unavailable, using CPU copy"); return false; }
  bool useTopCrt = which == 0 && crtMode != 0 && !crtFailed_ && winW > 0 && winH > 0;
  bool useBotCrt = which == 1 && crtMode != 0 && !bottomCrtFailed_ && winW > 0 && winH > 0;
  bool useCrt = useTopCrt || useBotCrt;
  int bufW = useCrt ? winW : w * scale;
  int bufH = useCrt ? winH : h * scale;
  if (surfWin_[which] != win || surfW_[which] != bufW || surfH_[which] != bufH) dropSurface(which);
  if (!win) return true;
  if (win == badWin_[which]) return false;
  if (surf_[which] == EGL_NO_SURFACE) {
    // CRT mode renders at the SurfaceView's native pixel resolution so scanlines and the
    // aperture mask align 1:1 with display pixels; sharp mode uses an integer multiple.
    ANativeWindow_setBuffersGeometry(win, bufW, bufH, visual_);
    // Display P3 as is (see tagColourSpace) when EGL offers it; EGL sets the window's
    // colour space from this, and would otherwise reset it to none.
    const char* ext = eglQueryString(dpy_, EGL_EXTENSIONS);
    bool p3 = ext && strstr(ext, "EGL_EXT_gl_colorspace_display_p3_passthrough");
    const EGLint p3Attrs[] = {0x309D /* EGL_GL_COLORSPACE_KHR */, 0x3490 /* ..._DISPLAY_P3_PASSTHROUGH_EXT */, EGL_NONE};
    surf_[which] = eglCreateWindowSurface(dpy_, cfg_, win, p3 ? p3Attrs : nullptr);
    if (surf_[which] == EGL_NO_SURFACE && p3) surf_[which] = eglCreateWindowSurface(dpy_, cfg_, win, nullptr);
    GLOG("gl: screen %d surface (%dx%d%s), Display P3 %s", which, bufW, bufH, useCrt ? " CRT" : "",
         p3 ? "through EGL" : "set on the window");
    if (surf_[which] == EGL_NO_SURFACE) {
      GLOG("gl: no surface for screen %d (0x%x), using CPU copy", which, eglGetError());
      badWin_[which] = win;
      return false;
    }
    tagColourSpace(win);   // after the surface: creating it sets the colour space itself
    surfWin_[which] = win;
    surfW_[which] = bufW;
    surfH_[which] = bufH;
  }
  if (!eglMakeCurrent(dpy_, surf_[which], surf_[which], ctx_)) { dropSurface(which); badWin_[which] = win; return false; }
  if (swapInt_[which] != swapInterval) {
    // 0: hand off without waiting at 60 Hz; 1: strict FIFO vsync lock for 120 Hz paired
    // Smooth/BFI swaps so SurfaceFlinger never drops or overwrites a frame in the queue.
    eglSwapInterval(dpy_, swapInterval);
    swapInt_[which] = swapInterval;
  }
  if (useTopCrt) {
    if (!crtProgram()) { crtFailed_ = true; dropSurface(which); return false; }
  } else if (useBotCrt) {
    if (!bottomCrtProgram()) { bottomCrtFailed_ = true; dropSurface(which); return false; }
  }
  if (!useCrt && !program()) { failed_ = true; dropSurface(which); return false; }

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
  } else if (upload) {
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
  }
  bool useMask = fixed && (shiftX != 0.0f || shiftY != 0.0f);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, mask_[which]);
  if (fixed && (upload || maskW_[which] != w || maskH_[which] != h)) {
    if (maskW_[which] != w || maskH_[which] != h) {
      glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, fixed);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      maskW_[which] = w; maskH_[which] = h;
    } else {
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, fixed);
    }
  }
  glViewport(0, 0, bufW, bufH);
  // Tell tile-based mobile GPUs (Adreno TBDR) not to load the previous frame's color
  // buffer from DRAM before our fullscreen pass overwrites every pixel.
  const GLenum discardColor = GL_COLOR;
  glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &discardColor);
  if (useTopCrt) {
    glUseProgram(crtProg_);
    glUniform1i(ucImg_, 0);
    glUniform1i(ucMask_, 1);
    glUniform2f(ucShift_, shiftX, shiftY);
    glUniform2i(ucSize_, w, h);
    glUniform2i(ucOutSize_, bufW, bufH);
    glUniform1i(ucUseMask_, useMask ? 1 : 0);
    glUniform2i(ucOrigin_, originX, originY);
    glUniform2i(ucVpOrigin_, 0, 0);
    glUniform1i(ucCurvature_, crtMode == 1 ? 1 : 0);
  } else if (useBotCrt) {
    glUseProgram(bottomCrtProg_);
    glUniform1i(ubImg_, 0);
    glUniform2i(ubSize_, w, h);
    glUniform2i(ubOutSize_, bufW, bufH);
    glUniform2i(ubOrigin_, originX, originY);
    glUniform2i(ubVpOrigin_, 0, 0);
  } else {
    glUseProgram(prog_);
    glUniform1i(uImg_, 0);
    glUniform1i(uMask_, 1);
    glUniform1i(uScale_, scale);
    glUniform2f(uShift_, shiftX, shiftY);
    glUniform2i(uSize_, w, h);
    glUniform1i(uUseMask_, useMask ? 1 : 0);
    glUniform2i(uOrigin_, originX, originY);
  }
  glDrawArrays(GL_TRIANGLES, 0, 3);
  if (which == 0 && eglPresentTime_ && presentNs > 0)
    eglPresentTime_(dpy_, surf_[which], presentNs);
  if (!eglSwapBuffers(dpy_, surf_[which])) {
    GLOG("gl: swap failed on screen %d (0x%x)", which, eglGetError());
    dropSurface(which);
  }
  return true;
}

bool GlPresenter::presentBlack(int which, ANativeWindow* win, int64_t presentNs, int swapInterval) {
  if (failed_ || dpy_ == EGL_NO_DISPLAY || ctx_ == EGL_NO_CONTEXT || !win) return false;
  if (surfWin_[which] != win || surf_[which] == EGL_NO_SURFACE) return false;
  if (!eglMakeCurrent(dpy_, surf_[which], surf_[which], ctx_)) { dropSurface(which); return false; }
  if (swapInt_[which] != swapInterval) {
    eglSwapInterval(dpy_, swapInterval);
    swapInt_[which] = swapInterval;
  }
  glViewport(0, 0, surfW_[which], surfH_[which]);
  const GLenum discardColor = GL_COLOR;
  glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &discardColor);
  glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  if (which == 0 && eglPresentTime_ && presentNs > 0)
    eglPresentTime_(dpy_, surf_[which], presentNs);
  if (!eglSwapBuffers(dpy_, surf_[which])) {
    GLOG("gl: black swap failed on screen %d (0x%x)", which, eglGetError());
    dropSurface(which);
    return false;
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
  crtProg_ = 0;
  bottomCrtProg_ = 0;
  crtFailed_ = false;
  bottomCrtFailed_ = false;
  for (int i = 0; i < 2; i++) tex_[i] = mask_[i] = 0, texW_[i] = texH_[i] = maskW_[i] = maskH_[i] = 0;
}
