// Desktop frontend (SDL2): two windows standing in for the handheld's two screens.
// Keys: arrows = d-pad, Z = B, X = A, A = Y, S = X, Q/W = L/R, Enter = Start,
// RShift = Select, Tab = next companion tab, F1 = toggle widescreen,
// F2 = cycle top CRT-Lottes (Off / Curved / Flat), F3 = toggle bottom CRT filter,
// F4 = toggle bottom window aspect (Thor 412x360 / Retroid Duo 4:3 480x360).
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <type_traits>
#include <vector>
#include "engine.h"

#ifdef EBT_HAS_GL
#include <SDL_opengl.h>
#include "crt_shader.h"

namespace {

// Minimal GL 3.3 Core presenter shared by both desktop windows (shares crt_shader.h
// with Android's GlPresenter, loaded via SDL_GL_GetProcAddress with no extra deps).
struct DesktopGl {
  SDL_GLContext ctx = nullptr;
  GLuint vao = 0, sharpProg = 0, crtProg = 0, bottomCrtProg = 0, tex = 0, mask = 0;
  int texW = 0, texH = 0, maskW = 0, maskH = 0;
  GLint usImg = -1, usMask = -1, usShift = -1, usSize = -1, usOutSize = -1, usVpOrigin = -1, usUseMask = -1;
  GLint ucImg = -1, ucMask = -1, ucShift = -1, ucSize = -1, ucOutSize = -1, ucOrigin = -1, ucVpOrigin = -1, ucUseMask = -1, ucCurvature = -1;
  GLint ubImg = -1, ubSize = -1, ubOutSize = -1, ubOrigin = -1, ubVpOrigin = -1;

  PFNGLCREATESHADERPROC pCreateShader = nullptr;
  PFNGLSHADERSOURCEPROC pShaderSource = nullptr;
  PFNGLCOMPILESHADERPROC pCompileShader = nullptr;
  PFNGLGETSHADERIVPROC pGetShaderiv = nullptr;
  PFNGLGETSHADERINFOLOGPROC pGetShaderInfoLog = nullptr;
  PFNGLDELETESHADERPROC pDeleteShader = nullptr;
  PFNGLCREATEPROGRAMPROC pCreateProgram = nullptr;
  PFNGLATTACHSHADERPROC pAttachShader = nullptr;
  PFNGLLINKPROGRAMPROC pLinkProgram = nullptr;
  PFNGLGETPROGRAMIVPROC pGetProgramiv = nullptr;
  PFNGLDELETEPROGRAMPROC pDeleteProgram = nullptr;
  PFNGLUSEPROGRAMPROC pUseProgram = nullptr;
  PFNGLGETUNIFORMLOCATIONPROC pGetUniformLocation = nullptr;
  PFNGLUNIFORM1IPROC pUniform1i = nullptr;
  PFNGLUNIFORM2IPROC pUniform2i = nullptr;
  PFNGLUNIFORM2FPROC pUniform2f = nullptr;
  PFNGLACTIVETEXTUREPROC pActiveTexture = nullptr;
  PFNGLGENVERTEXARRAYSPROC pGenVertexArrays = nullptr;
  PFNGLBINDVERTEXARRAYPROC pBindVertexArray = nullptr;
  PFNGLDELETEVERTEXARRAYSPROC pDeleteVertexArrays = nullptr;

  bool loadProcs() {
    auto load = [](auto& fn, const char* name) {
      fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(SDL_GL_GetProcAddress(name));
      return fn != nullptr;
    };
    return load(pCreateShader, "glCreateShader") && load(pShaderSource, "glShaderSource") &&
           load(pCompileShader, "glCompileShader") && load(pGetShaderiv, "glGetShaderiv") &&
           load(pGetShaderInfoLog, "glGetShaderInfoLog") && load(pDeleteShader, "glDeleteShader") &&
           load(pCreateProgram, "glCreateProgram") && load(pAttachShader, "glAttachShader") &&
           load(pLinkProgram, "glLinkProgram") && load(pGetProgramiv, "glGetProgramiv") &&
           load(pDeleteProgram, "glDeleteProgram") && load(pUseProgram, "glUseProgram") &&
           load(pGetUniformLocation, "glGetUniformLocation") && load(pUniform1i, "glUniform1i") &&
           load(pUniform2i, "glUniform2i") && load(pUniform2f, "glUniform2f") && load(pActiveTexture, "glActiveTexture") &&
           load(pGenVertexArrays, "glGenVertexArrays") && load(pBindVertexArray, "glBindVertexArray") &&
           load(pDeleteVertexArrays, "glDeleteVertexArrays");
  }

  GLuint compile(GLenum type, const char* body) {
    std::string src = std::string("#version 330 core\n") + body;
    const char* p = src.c_str();
    GLuint s = pCreateShader(type);
    pShaderSource(s, 1, &p, nullptr);
    pCompileShader(s);
    GLint ok = 0;
    pGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[512] = {};
      pGetShaderInfoLog(s, sizeof log, nullptr, log);
      fprintf(stderr, "gl shader error: %s\n", log);
      pDeleteShader(s);
      return 0;
    }
    return s;
  }

  GLuint link(const char* fragBody) {
    GLuint v = compile(GL_VERTEX_SHADER, ebt::kPresentVertBody);
    GLuint f = compile(GL_FRAGMENT_SHADER, fragBody);
    if (!v || !f) {
      if (v) pDeleteShader(v);
      if (f) pDeleteShader(f);
      return 0;
    }
    GLuint prog = pCreateProgram();
    pAttachShader(prog, v);
    pAttachShader(prog, f);
    pLinkProgram(prog);
    pDeleteShader(v);
    pDeleteShader(f);
    GLint ok = 0;
    pGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
      pDeleteProgram(prog);
      return 0;
    }
    return prog;
  }

  bool init(SDL_Window* win, bool vsync) {
    ctx = SDL_GL_CreateContext(win);
    if (!ctx) return false;
    SDL_GL_SetSwapInterval(vsync ? 1 : 0);
    if (!loadProcs()) { shutdown(); return false; }

    static const char* kDesktopSharpFrag = R"(
uniform sampler2D img;
uniform sampler2D mask;
uniform vec2 shift;
uniform ivec2 size;
uniform ivec2 outSize;
uniform ivec2 vpOrigin;
uniform int useMask;
out vec4 color;
void main() {
  vec2 outF = vec2(outSize);
  vec2 op = gl_FragCoord.xy - vec2(vpOrigin);
  op.y = outF.y - op.y;
  if (op.x < 0.0 || op.y < 0.0 || op.x >= outF.x || op.y >= outF.y) {
    color = vec4(0.0, 0.0, 0.0, 1.0);
    return;
  }
  vec2 p = op * vec2(size) / outF;
  ivec2 f = clamp(ivec2(floor(p)), ivec2(0), size - 1);
  vec3 c = texelFetch(img, f, 0).bgr;
  if (useMask == 1) {
    ivec2 s = clamp(ivec2(floor(p + shift)), ivec2(0), size - 1);
    if (texelFetch(mask, f, 0).r == 0.0 && texelFetch(mask, s, 0).r == 0.0)
      c = texelFetch(img, s, 0).bgr;
  }
  color = vec4(c, 1.0);
}
)";
    sharpProg = link(kDesktopSharpFrag);
    crtProg = link(ebt::kCrtFragBody);
    bottomCrtProg = link(ebt::kBottomCrtFragBody);
    if (!sharpProg || !crtProg || !bottomCrtProg) { shutdown(); return false; }

    usImg = pGetUniformLocation(sharpProg, "img");
    usMask = pGetUniformLocation(sharpProg, "mask");
    usShift = pGetUniformLocation(sharpProg, "shift");
    usSize = pGetUniformLocation(sharpProg, "size");
    usOutSize = pGetUniformLocation(sharpProg, "outSize");
    usVpOrigin = pGetUniformLocation(sharpProg, "vpOrigin");
    usUseMask = pGetUniformLocation(sharpProg, "useMask");

    ucImg = pGetUniformLocation(crtProg, "img");
    ucMask = pGetUniformLocation(crtProg, "mask");
    ucShift = pGetUniformLocation(crtProg, "shift");
    ucSize = pGetUniformLocation(crtProg, "size");
    ucOutSize = pGetUniformLocation(crtProg, "outSize");
    ucOrigin = pGetUniformLocation(crtProg, "origin");
    ucVpOrigin = pGetUniformLocation(crtProg, "vpOrigin");
    ucUseMask = pGetUniformLocation(crtProg, "useMask");
    ucCurvature = pGetUniformLocation(crtProg, "curvature");

    ubImg = pGetUniformLocation(bottomCrtProg, "img");
    ubSize = pGetUniformLocation(bottomCrtProg, "size");
    ubOutSize = pGetUniformLocation(bottomCrtProg, "outSize");
    ubOrigin = pGetUniformLocation(bottomCrtProg, "origin");
    ubVpOrigin = pGetUniformLocation(bottomCrtProg, "vpOrigin");

    pGenVertexArrays(1, &vao);
    glGenTextures(1, &tex);
    glGenTextures(1, &mask);
    return true;
  }

  // crtMode: 0 = sharp, 1 = top CRT-Lottes curved, 2 = top CRT-Lottes flat, 3 = bottom CRT filter
  void present(SDL_Window* win, const uint32_t* px, int w, int h, const uint8_t* fixed,
               float shiftX, float shiftY, int crtMode) {
    SDL_GL_MakeCurrent(win, ctx);
    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(win, &dw, &dh);
    if (dw <= 0 || dh <= 0) return;

    int vpW = dw, vpH = (int)((long long)dw * h / w);
    if (vpH > dh) { vpH = dh; vpW = (int)((long long)dh * w / h); }
    int vpX = (dw - vpW) / 2, vpY = (dh - vpH) / 2;

    glViewport(0, 0, dw, dh);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    pActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    if (texW != w || texH != h) {
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      texW = w; texH = h;
    } else {
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }

    bool useMask = fixed && (shiftX != 0.0f || shiftY != 0.0f);
    pActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, mask);
    if (useMask) {
      if (maskW != w || maskH != h) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, fixed);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        maskW = w; maskH = h;
      } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, fixed);
      }
    }

    glViewport(vpX, vpY, vpW, vpH);
    pBindVertexArray(vao);
    if (crtMode == 1 || crtMode == 2) {
      pUseProgram(crtProg);
      pUniform1i(ucImg, 0);
      pUniform1i(ucMask, 1);
      pUniform2f(ucShift, shiftX, shiftY);
      pUniform2i(ucSize, w, h);
      pUniform2i(ucOutSize, vpW, vpH);
      pUniform1i(ucUseMask, useMask ? 1 : 0);
      pUniform2i(ucOrigin, 0, 0);
      pUniform2i(ucVpOrigin, vpX, vpY);
      pUniform1i(ucCurvature, crtMode == 1 ? 1 : 0);
    } else if (crtMode == 3) {
      pUseProgram(bottomCrtProg);
      pUniform1i(ubImg, 0);
      pUniform2i(ubSize, w, h);
      pUniform2i(ubOutSize, vpW, vpH);
      pUniform2i(ubOrigin, 0, 0);
      pUniform2i(ubVpOrigin, vpX, vpY);
    } else {
      pUseProgram(sharpProg);
      pUniform1i(usImg, 0);
      pUniform1i(usMask, 1);
      pUniform2f(usShift, shiftX, shiftY);
      pUniform2i(usSize, w, h);
      pUniform2i(usOutSize, vpW, vpH);
      pUniform2i(usVpOrigin, vpX, vpY);
      pUniform1i(usUseMask, useMask ? 1 : 0);
    }
    glDrawArrays(GL_TRIANGLES, 0, 3);
    SDL_GL_SwapWindow(win);
  }

  void shutdown() {
    if (tex) glDeleteTextures(1, &tex);
    if (mask) glDeleteTextures(1, &mask);
    if (vao && pDeleteVertexArrays) pDeleteVertexArrays(1, &vao);
    if (sharpProg && pDeleteProgram) pDeleteProgram(sharpProg);
    if (crtProg && pDeleteProgram) pDeleteProgram(crtProg);
    if (bottomCrtProg && pDeleteProgram) pDeleteProgram(bottomCrtProg);
    if (ctx) SDL_GL_DeleteContext(ctx);
    tex = mask = vao = sharpProg = crtProg = bottomCrtProg = 0;
    ctx = nullptr;
  }
};

}  // namespace
#endif

static void syncBottomWidth(SDL_Window* wBot, ebt::Engine& eng) {
  int ww = 0, wh = 0;
  SDL_GetWindowSize(wBot, &ww, &wh);
  if (ww > 0 && wh > 0) eng.setBottomWidth((int)std::lround((double)ebt::kBottomH * ww / wh));
}

static bool mapBottomTouch(SDL_Window* wBot, int bw, int bh, int mx, int my, int& ox, int& oy) {
  int ww = 0, wh = 0;
  SDL_GetWindowSize(wBot, &ww, &wh);
  if (ww <= 0 || wh <= 0) return false;
  int vpW = ww, vpH = (int)((long long)ww * bh / bw);
  if (vpH > wh) { vpH = wh; vpW = (int)((long long)wh * bw / bh); }
  int vpX = (ww - vpW) / 2, vpY = (wh - vpH) / 2;
  ox = std::clamp((mx - vpX) * bw / std::max(1, vpW), 0, bw - 1);
  oy = std::clamp((my - vpY) * bh / std::max(1, vpH), 0, bh - 1);
  return true;
}

int main(int argc, char** argv) {
  if (argc < 2) { fprintf(stderr, "usage: ebthor <rom.sfc> [save-dir]\n"); return 1; }
  std::ifstream f(argv[1], std::ios::binary);
  std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)), {});
  ebt::Engine eng;
  if (rom.empty() || !eng.loadRom(rom.data(), rom.size(), argc > 2 ? argv[2] : ".")) {
    fprintf(stderr, "could not load a supported ROM from %s\n", argv[1]);
    return 1;
  }
  SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

  Uint32 winFlags = SDL_WINDOW_RESIZABLE;
#ifdef EBT_HAS_GL
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  winFlags |= SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI;
#endif
  SDL_Window* wTop = SDL_CreateWindow("EB Thor - top", 80, 60, 1200, 672, winFlags);
  SDL_Window* wBot = SDL_CreateWindow("EB Thor - bottom", 80, 780, 960, 720, winFlags);
  syncBottomWidth(wBot, eng);

  SDL_Renderer* rTop = nullptr;
  SDL_Renderer* rBot = nullptr;
  SDL_Texture* tTop = nullptr;
  SDL_Texture* tBot = nullptr;
  int texW = 0, botTexW = 0;
#ifdef EBT_HAS_GL
  DesktopGl glTop, glBot;
  bool useGlTop = glTop.init(wTop, true);
  bool useGlBot = glBot.init(wBot, false);
  if (!useGlTop) {
    fprintf(stderr, "OpenGL 3.3 unavailable on top window: falling back to SDL_Renderer\n");
    rTop = SDL_CreateRenderer(wTop, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  }
  if (!useGlBot) {
    rBot = SDL_CreateRenderer(wBot, -1, SDL_RENDERER_ACCELERATED);
  }
#else
  rTop = SDL_CreateRenderer(wTop, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  rBot = SDL_CreateRenderer(wBot, -1, SDL_RENDERER_ACCELERATED);
#endif

  SDL_AudioSpec want = {}, have;
  want.freq = 48000; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
  SDL_AudioDeviceID dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (dev) SDL_PauseAudioDevice(dev, 0);
  std::vector<int16_t> samples(800 * 2);
  Uint32 botId = SDL_GetWindowID(wBot);
  bool run = true;
  while (run) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE)) run = false;
      if (e.type == SDL_WINDOWEVENT && e.window.windowID == botId &&
          (e.window.event == SDL_WINDOWEVENT_RESIZED || e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED))
        syncBottomWidth(wBot, eng);
      if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
        bool d = e.type == SDL_KEYDOWN;
        int b = -1;
        switch (e.key.keysym.sym) {
          case SDLK_z: b = ebt::kB; break;      case SDLK_x: b = ebt::kA; break;
          case SDLK_a: b = ebt::kY; break;      case SDLK_s: b = ebt::kX; break;
          case SDLK_q: b = ebt::kL; break;      case SDLK_w: b = ebt::kR; break;
          case SDLK_RETURN: b = ebt::kStart; break; case SDLK_RSHIFT: b = ebt::kSelect; break;
          case SDLK_UP: b = ebt::kUp; break;    case SDLK_DOWN: b = ebt::kDown; break;
          case SDLK_LEFT: b = ebt::kLeft; break; case SDLK_RIGHT: b = ebt::kRight; break;
          case SDLK_TAB: if (d && !e.key.repeat) eng.uiAction(ebt::UiAction::NextTab); break;
          case SDLK_F1: if (d && !e.key.repeat) eng.setWidescreen(eng.widescreen() ? 0 : 72); break;
          case SDLK_F2: if (d && !e.key.repeat) eng.cycleCrtMode(); break;
          case SDLK_F3: if (d && !e.key.repeat) eng.toggleBottomCrt(); break;
          case SDLK_F4:
            if (d && !e.key.repeat) {
              bool toDuo = eng.bottomW() <= ebt::kBottomW;
              SDL_SetWindowSize(wBot, toDuo ? 960 : ebt::kBottomW * 2, ebt::kBottomH * 2);
              syncBottomWidth(wBot, eng);
            }
            break;
        }
        if (b >= 0 && !e.key.repeat) eng.setButton(b, d);
      }
      if ((e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) && e.button.windowID == botId) {
        int bx = e.button.x, by = e.button.y;
#ifdef EBT_HAS_GL
        if (useGlBot) mapBottomTouch(wBot, eng.bottomW(), eng.bottomH(), e.button.x, e.button.y, bx, by);
#endif
        eng.touch(bx, by, e.type == SDL_MOUSEBUTTONDOWN ? ebt::kTouchDown : ebt::kTouchUp);
      }
      if (e.type == SDL_MOUSEMOTION && e.motion.windowID == botId && (e.motion.state & SDL_BUTTON_LMASK)) {
        int bx = e.motion.x, by = e.motion.y;
#ifdef EBT_HAS_GL
        if (useGlBot) mapBottomTouch(wBot, eng.bottomW(), eng.bottomH(), e.motion.x, e.motion.y, bx, by);
#endif
        eng.touch(bx, by, ebt::kTouchMove);
      }
      if (e.type == SDL_MOUSEWHEEL && e.wheel.windowID == botId)
        eng.uiAction(e.wheel.y > 0 ? ebt::UiAction::ScrollUp : ebt::UiAction::ScrollDown);
    }
    eng.runFrame();
    eng.audio(samples.data(), 800);
    if (dev && SDL_GetQueuedAudioSize(dev) < 800 * 4 * 6) SDL_QueueAudio(dev, samples.data(), 800 * 4);
#ifdef EBT_HAS_GL
    if (useGlTop) {
      glTop.present(wTop, eng.topPixels(), eng.topW(), eng.topH(), eng.topFixed(),
                    eng.topShiftX(), eng.topShiftY(), eng.crtMode());
    } else
#endif
    {
      if (texW != eng.topW()) {
        if (tTop) SDL_DestroyTexture(tTop);
        texW = eng.topW();
        tTop = SDL_CreateTexture(rTop, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, texW, eng.topH());
        SDL_RenderSetLogicalSize(rTop, texW, eng.topH());
      }
      SDL_UpdateTexture(tTop, nullptr, eng.topPixels(), texW * 4);
      SDL_RenderClear(rTop); SDL_RenderCopy(rTop, tTop, nullptr, nullptr); SDL_RenderPresent(rTop);
    }
#ifdef EBT_HAS_GL
    if (useGlBot) {
      glBot.present(wBot, eng.bottomPixels(), eng.bottomW(), eng.bottomH(), nullptr, 0, 0,
                    eng.bottomCrt() ? 3 : 0);
    } else
#endif
    {
      if (botTexW != eng.bottomW()) {
        if (tBot) SDL_DestroyTexture(tBot);
        botTexW = eng.bottomW();
        tBot = SDL_CreateTexture(rBot, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, botTexW, eng.bottomH());
        SDL_RenderSetLogicalSize(rBot, botTexW, eng.bottomH());
      }
      SDL_UpdateTexture(tBot, nullptr, eng.bottomPixels(), botTexW * 4);
      SDL_RenderClear(rBot); SDL_RenderCopy(rBot, tBot, nullptr, nullptr); SDL_RenderPresent(rBot);
    }
  }
  eng.flush();
#ifdef EBT_HAS_GL
  if (useGlTop) glTop.shutdown();
  if (useGlBot) glBot.shutdown();
#endif
  SDL_Quit();
  return 0;
}
