// Desktop frontend (SDL2): two windows standing in for the handheld's two screens.
// Keys: arrows = d-pad, Z = B, X = A, A = Y, S = X, Q/W = L/R, Enter = Start,
// RShift = Select, Tab = next companion tab, F1 = toggle widescreen.
#include <SDL.h>
#include <cstdio>
#include <fstream>
#include <vector>
#include "engine.h"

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
  SDL_Window* wTop = SDL_CreateWindow("EB Thor - top", 80, 60, 1200, 672, SDL_WINDOW_RESIZABLE);
  SDL_Window* wBot = SDL_CreateWindow("EB Thor - bottom", 80, 780, ebt::kBottomW * 2, ebt::kBottomH * 2, SDL_WINDOW_RESIZABLE);
  SDL_Renderer* rTop = SDL_CreateRenderer(wTop, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  SDL_Renderer* rBot = SDL_CreateRenderer(wBot, -1, SDL_RENDERER_ACCELERATED);
  SDL_RenderSetLogicalSize(rBot, ebt::kBottomW, ebt::kBottomH);
  SDL_Texture* tTop = nullptr;
  int texW = 0;
  SDL_Texture* tBot = SDL_CreateTexture(rBot, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, ebt::kBottomW, ebt::kBottomH);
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
        }
        if (b >= 0 && !e.key.repeat) eng.setButton(b, d);
      }
      if ((e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) && e.button.windowID == botId)
        eng.touch(e.button.x, e.button.y, e.type == SDL_MOUSEBUTTONDOWN ? ebt::kTouchDown : ebt::kTouchUp);
      if (e.type == SDL_MOUSEMOTION && e.motion.windowID == botId && (e.motion.state & SDL_BUTTON_LMASK))
        eng.touch(e.motion.x, e.motion.y, ebt::kTouchMove);
      if (e.type == SDL_MOUSEWHEEL && e.wheel.windowID == botId)
        eng.uiAction(e.wheel.y > 0 ? ebt::UiAction::ScrollUp : ebt::UiAction::ScrollDown);
    }
    eng.runFrame();
    eng.audio(samples.data(), 800);
    if (dev && SDL_GetQueuedAudioSize(dev) < 800 * 4 * 6) SDL_QueueAudio(dev, samples.data(), 800 * 4);
    if (texW != eng.topW()) {
      if (tTop) SDL_DestroyTexture(tTop);
      texW = eng.topW();
      tTop = SDL_CreateTexture(rTop, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, texW, eng.topH());
      SDL_RenderSetLogicalSize(rTop, texW, eng.topH());
    }
    SDL_UpdateTexture(tTop, nullptr, eng.topPixels(), texW * 4);
    SDL_UpdateTexture(tBot, nullptr, eng.bottomPixels(), ebt::kBottomW * 4);
    SDL_RenderClear(rTop); SDL_RenderCopy(rTop, tTop, nullptr, nullptr); SDL_RenderPresent(rTop);
    SDL_RenderClear(rBot); SDL_RenderCopy(rBot, tBot, nullptr, nullptr); SDL_RenderPresent(rBot);
  }
  eng.flush();
  SDL_Quit();
  return 0;
}
