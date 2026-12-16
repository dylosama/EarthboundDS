// GPU presenter: uploads each frame at its own size and lets the GPU scale it up
// (nearest neighbour, whole-number factor), instead of the CPU writing every enlarged
// pixel. Same picture as the CPU path, including sub-pixel scrolling, at a fraction of
// the CPU time and memory traffic. All calls must come from one thread.
#pragma once
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/native_window.h>
#include <cstdint>

// Marks a window's pictures as Display P3, the panels' own colour mode (see gl_present.cpp).
void tagColourSpace(ANativeWindow* win);

class GlPresenter {
 public:
  // false: GL is unavailable for this window, use the CPU path for it instead.
  // crtMode: 0 = sharp nearest-neighbour; screen 0: 1 = CRT-Lottes curved, 2 = flat;
  // screen 1: non-zero = simplified flat CRT companion filter (native surface size).
  bool present(int which, ANativeWindow* win, const uint32_t* px, int w, int h, int scale,
               const uint8_t* fixed, int shiftX, int shiftY, int originX = 0, int originY = 0,
               int crtMode = 0, int winW = 0, int winH = 0);
  // origin: the picture moved by that many buffer pixels (right, down); the rest is black.
  void shutdown();

 private:
  bool init();
  bool program();
  bool crtProgram();
  bool bottomCrtProgram();
  void dropSurface(int which);
  bool failed_ = false;
  bool crtFailed_ = false;
  bool bottomCrtFailed_ = false;
  EGLDisplay dpy_ = EGL_NO_DISPLAY;
  EGLConfig cfg_ = nullptr;
  EGLContext ctx_ = EGL_NO_CONTEXT;
  EGLint visual_ = 0;
  EGLSurface surf_[2] = {EGL_NO_SURFACE, EGL_NO_SURFACE};
  ANativeWindow* surfWin_[2] = {nullptr, nullptr};
  int surfW_[2] = {0, 0}, surfH_[2] = {0, 0};
  bool noWait_[2] = {false, false};   // surface set to hand off without waiting
  ANativeWindow* badWin_[2] = {nullptr, nullptr};   // windows GL could not take
  GLuint prog_ = 0, crtProg_ = 0, bottomCrtProg_ = 0, tex_[2] = {0, 0}, mask_[2] = {0, 0};
  int texW_[2] = {0, 0}, texH_[2] = {0, 0}, maskW_[2] = {0, 0}, maskH_[2] = {0, 0};
  GLint uScale_ = -1, uShift_ = -1, uSize_ = -1, uUseMask_ = -1, uImg_ = -1, uMask_ = -1, uOrigin_ = -1;
  GLint ucShift_ = -1, ucSize_ = -1, ucOutSize_ = -1, ucUseMask_ = -1, ucImg_ = -1, ucMask_ = -1, ucOrigin_ = -1, ucVpOrigin_ = -1, ucCurvature_ = -1;
  GLint ubSize_ = -1, ubOutSize_ = -1, ubImg_ = -1, ubOrigin_ = -1, ubVpOrigin_ = -1;
};
