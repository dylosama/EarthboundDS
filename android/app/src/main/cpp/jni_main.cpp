// Android glue: owns the emulation thread, blits both screens into their
// Surfaces, plays audio through AAudio and forwards input from Java.
#include <jni.h>
#include <aaudio/AAudio.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <atomic>
#include <chrono>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "engine.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "ebthor", __VA_ARGS__)

namespace {

std::mutex gLock;                 // guards engine + windows
ebt::Engine* gEngine = nullptr;
ANativeWindow* gWin[2] = {nullptr, nullptr};   // 0 = top (game), 1 = bottom (companion)
std::thread gThread;
std::atomic<bool> gRun{false}, gPaused{false};
AAudioStream* gAudio = nullptr;
const int kRate = 48000, kFramesPerTick = kRate / 60;

// Integer-upscale src into the window buffer (nearest), letting the compositor
// do the final fit. Keeps pixels crisp without a GL dependency.
void present(ANativeWindow* win, const uint32_t* src, int w, int h, int scale) {
  if (!win) return;
  int bw = w * scale, bh = h * scale;
  if (ANativeWindow_getWidth(win) != bw || ANativeWindow_getHeight(win) != bh)
    ANativeWindow_setBuffersGeometry(win, bw, bh, WINDOW_FORMAT_RGBX_8888);
  ANativeWindow_Buffer buf;
  if (ANativeWindow_lock(win, &buf, nullptr) != 0) return;
  int cw = buf.width < bw ? buf.width : bw, chh = buf.height < bh ? buf.height : bh;
  for (int y = 0; y < chh; y++) {
    uint32_t* d = (uint32_t*)((uint8_t*)buf.bits + (size_t)y * buf.stride * 4);
    const uint32_t* s = src + (y / scale) * w;
    for (int x = 0; x < cw; x++) {
      uint32_t p = s[x / scale];   // 0x00RRGGBB -> memory order R,G,B,X
      d[x] = 0xff000000u | ((p & 0xff) << 16) | (p & 0xff00) | ((p >> 16) & 0xff);
    }
  }
  ANativeWindow_unlockAndPost(win);
}

void openAudio() {
  AAudioStreamBuilder* b = nullptr;
  if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
  AAudioStreamBuilder_setSampleRate(b, kRate);
  AAudioStreamBuilder_setChannelCount(b, 2);
  AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
  AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
  if (AAudioStreamBuilder_openStream(b, &gAudio) == AAUDIO_OK) {
    AAudioStream_setBufferSizeInFrames(gAudio, kFramesPerTick * 4);
    AAudioStream_requestStart(gAudio);
  } else {
    gAudio = nullptr;
  }
  AAudioStreamBuilder_delete(b);
}

void loop() {
  using clock = std::chrono::steady_clock;
  std::vector<int16_t> samples(kFramesPerTick * 2);
  auto next = clock::now();
  const auto tick = std::chrono::nanoseconds(16639267);  // NTSC SNES frame
  while (gRun) {
    if (gPaused) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); next = clock::now(); continue; }
    {
      std::lock_guard<std::mutex> g(gLock);
      gEngine->runFrame();
      gEngine->audio(samples.data(), kFramesPerTick);
      present(gWin[0], gEngine->topPixels(), gEngine->topW(), gEngine->topH(), 4);
      present(gWin[1], gEngine->bottomPixels(), gEngine->bottomW(), gEngine->bottomH(), 3);
    }
    // Never block on audio: drop samples if the device buffer is full.
    if (gAudio) AAudioStream_write(gAudio, samples.data(), kFramesPerTick, 0);
    next += tick;
    auto now = clock::now();
    if (next > now) std::this_thread::sleep_until(next);
    else if (now - next > std::chrono::milliseconds(100)) next = now;  // fell behind: resync
  }
}

}  // namespace

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_ebthor_app_Native_start(JNIEnv* env, jclass, jstring jrom, jstring jdir) {
  const char* rom = env->GetStringUTFChars(jrom, nullptr);
  const char* dir = env->GetStringUTFChars(jdir, nullptr);
  std::ifstream f(rom, std::ios::binary);
  std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), {});
  bool ok = false;
  {
    std::lock_guard<std::mutex> g(gLock);
    if (!gEngine) gEngine = new ebt::Engine();
    ok = !data.empty() && gEngine->loadRom(data.data(), data.size(), dir);
  }
  env->ReleaseStringUTFChars(jrom, rom);
  env->ReleaseStringUTFChars(jdir, dir);
  if (ok && !gRun) {
    openAudio();
    gRun = true;
    gThread = std::thread(loop);
  }
  LOGI("start: %s", ok ? "ok" : "failed");
  return ok;
}

JNIEXPORT void JNICALL Java_com_ebthor_app_Native_setSurface(JNIEnv* env, jclass, jint which, jobject surface) {
  std::lock_guard<std::mutex> g(gLock);
  if (which < 0 || which > 1) return;
  if (gWin[which]) { ANativeWindow_release(gWin[which]); gWin[which] = nullptr; }
  if (surface) gWin[which] = ANativeWindow_fromSurface(env, surface);
}

JNIEXPORT void JNICALL Java_com_ebthor_app_Native_button(JNIEnv*, jclass, jint button, jboolean down) {
  std::lock_guard<std::mutex> g(gLock);
  if (gEngine) gEngine->setButton(button, down);
}

JNIEXPORT void JNICALL Java_com_ebthor_app_Native_touch(JNIEnv*, jclass, jint x, jint y, jint action) {
  std::lock_guard<std::mutex> g(gLock);
  if (gEngine) gEngine->touch(x, y, action);
}

JNIEXPORT void JNICALL Java_com_ebthor_app_Native_uiAction(JNIEnv*, jclass, jint action) {
  std::lock_guard<std::mutex> g(gLock);
  if (gEngine) gEngine->uiAction((ebt::UiAction)action);
}

JNIEXPORT void JNICALL Java_com_ebthor_app_Native_setPaused(JNIEnv*, jclass, jboolean paused) {
  gPaused = paused;
  std::lock_guard<std::mutex> g(gLock);
  if (gEngine && paused) gEngine->flush();
  if (gAudio) { if (paused) AAudioStream_requestPause(gAudio); else AAudioStream_requestStart(gAudio); }
}

JNIEXPORT jint JNICALL Java_com_ebthor_app_Native_topWidth(JNIEnv*, jclass) { return gEngine ? gEngine->topW() : 256; }
JNIEXPORT jint JNICALL Java_com_ebthor_app_Native_topHeight(JNIEnv*, jclass) { return gEngine ? gEngine->topH() : 224; }
JNIEXPORT jint JNICALL Java_com_ebthor_app_Native_bottomWidth(JNIEnv*, jclass) { return ebt::kBottomW; }
JNIEXPORT jint JNICALL Java_com_ebthor_app_Native_bottomHeight(JNIEnv*, jclass) { return ebt::kBottomH; }

}  // extern "C"
