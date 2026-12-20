// Shared GLSL shaders for presenting the top game screen, including Timothy Lottes'
// Public Domain CRT shader (from RetroArch's libretro/glsl-shaders/crt/shaders/crt-lottes.glsl)
// adapted for Earthbound DS's widescreen (400x224) and 4:3 (256x224) output,
// sharp sub-pixel smooth scrolling, and OLED pixel shift.
//
// CRT-Lottes algorithm:
//   Public Domain CRT styled scan-line shader by Timothy Lottes
//   Source: https://github.com/libretro/glsl-shaders/blob/master/crt/shaders/crt-lottes.glsl
#pragma once

namespace ebt {

// Fullscreen-triangle vertex shader shared by both the sharp and CRT passes
// (prepend "#version 300 es\n" on GLES3 or "#version 330 core\n" on desktop GL).
inline constexpr const char* kPresentVertBody = R"(
void main() {
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Sharp integer-scaled presenter (CRT Off).
// Pixels are 0x00RRGGBB words, so in memory B,G,R,X: read them back with .bgr.
// Sub-pixel scrolling: scenery is sampled `shift` screen pixels further on; pixels
// tagged in the mask (text windows, party sprites) stay put, and where the shifted
// sample lands on a tagged pixel the unshifted scenery stands in.
inline constexpr const char* kSharpFragBody = R"(
uniform sampler2D img;
uniform sampler2D mask;
uniform int scale;
uniform vec2 shift;
uniform ivec2 size;
uniform int useMask;
uniform ivec2 origin;
out vec4 color;
void main() {
  ivec2 op = ivec2(gl_FragCoord.xy);
  op.y = size.y * scale - 1 - op.y;
  op -= origin;
  if (any(lessThan(op, ivec2(0))) || any(greaterThanEqual(op, size * scale))) {
    color = vec4(0.0, 0.0, 0.0, 1.0);
    return;
  }
  ivec2 f = op / scale;
  vec3 c = texelFetch(img, f, 0).bgr;
  if (useMask == 1) {
    vec2 p = (vec2(op) + vec2(0.5)) / float(scale);
    ivec2 s = clamp(ivec2(floor(p + shift)), ivec2(0), size - 1);
    if (texelFetch(mask, f, 0).r == 0.0 && texelFetch(mask, s, 0).r == 0.0)
      c = texelFetch(img, s, 0).bgr;
  }
  color = vec4(c, 1.0);
}
)";

// Public Domain CRT-Lottes fragment shader adapted and optimized for mobile GPUs
// (AYN Thor Adreno 740, Retroid Pocket Duo Adreno 722, Duo Lite Adreno 610):
// - Compact 3x3 neighborhood fetch (9 taps total) with no bloom halo so white text
//   on dark dialogue boxes stays crisp with pure OLED blacks.
// - Branchless gamma 2.4 -> 2.2 contrast curve with zero highlight boost/clipping
//   (kMaskLight = 1.0) so bright clouds, snow, and pastel highlights keep full detail.
// - Aspect-balanced spherical barrel warp + anti-aliased rounded glass bezel so
//   curvature looks natural on both 16:9 (400x224) and 4:3 (256x224).
// - Sharp RGB/PVM tuning (kHardPix = -8.0, kHardScan = -14.5), progressive 224p
//   (no interlacing), and branchless PenTile-friendly shadow mask.
// - Smooth scrolling shifts the continuous CRT sampling coordinate directly for
//   non-masked scenery (never pre-blurs texels), so both Ness and the scrolling
//   background stay equally sharp on every frame.
// - curvature == 1: curved glass + rounded corners; curvature == 0: flat CRT.
inline constexpr const char* kCrtFragBody = R"(
uniform sampler2D img;
uniform sampler2D mask;
uniform vec2 shift;
uniform ivec2 size;
uniform ivec2 outSize;
uniform int useMask;
uniform ivec2 origin;
uniform ivec2 vpOrigin;
uniform int curvature;
out vec4 color;

const float kHardScan = -14.5;
const float kHardPix = -8.0;
const float kWarpY = 0.036;
const float kCornerSize = 0.016;
const float kMaskDark = 0.72;
const float kMaskLight = 1.00;
const float kDisplayGammaInv = 1.0 / 2.2;

// Fast branchless gamma ~2.4 decode (zero pow() ops, full 0..1 highlight headroom).
vec3 toLinear(vec3 c) {
  return c * c * (0.48 * c + 0.52);
}

// Display gamma 2.2 encode (2.4/2.2 contrast curve with zero highlight clipping).
vec3 toDisplay(vec3 c) {
  return pow(max(c, vec3(0.0)), vec3(kDisplayGammaInv));
}

vec3 fetchLinear(ivec2 cell, ivec2 maxCell, bool scrollBg, vec3 fallback) {
  cell = clamp(cell, ivec2(0), maxCell);
  vec3 c = (scrollBg && texelFetch(mask, cell, 0).r != 0.0)
      ? fallback
      : texelFetch(img, cell, 0).bgr;
  return toLinear(c);
}

vec3 gaus3(float dst, float scale) {
  vec3 d = vec3(dst - 1.0, dst, dst + 1.0);
  return exp2(scale * d * d);
}

// Aspect-balanced Lottes barrel warp: scales horizontal warp with display height/width
// so 16:9 widescreen and 4:3 screens curve evenly without over-bowing the wide edges.
vec2 warpCoord(vec2 uv, float aspectY) {
  vec2 p = uv * 2.0 - 1.0;
  float warpX = kWarpY * aspectY;
  p *= vec2(1.0 + (p.y * p.y) * warpX, 1.0 + (p.x * p.x) * kWarpY);
  return p * 0.5 + 0.5;
}

// Anti-aliased rounded glass border for curved mode.
float borderMask(vec2 pos, vec2 aspect, float pxWidth) {
  vec2 c = min(pos, vec2(1.0) - pos) * aspect;
  vec2 cdist = vec2(kCornerSize);
  vec2 d = cdist - min(c, cdist);
  float dist = sqrt(dot(d, d));
  return smoothstep(0.0, pxWidth * 1.5, cdist.x - dist);
}

// Branchless stretched VGA-style Lottes shadow mask (PenTile-friendly balance).
vec3 shadowMask(vec2 pos) {
  float p = fract((pos.x + pos.y * 3.0) * 0.16666667);
  float r = step(p, 0.33333334);
  float b = step(0.66666667, p);
  float g = 1.0 - r - b;
  return vec3(kMaskDark) + vec3(r, g, b) * (kMaskLight - kMaskDark);
}

void main() {
  vec2 outF = vec2(outSize);
  vec2 op = gl_FragCoord.xy - vec2(vpOrigin);
  op.y = outF.y - op.y;
  op -= vec2(origin);
  if (op.x < 0.0 || op.y < 0.0 || op.x >= outF.x || op.y >= outF.y) {
    color = vec4(0.0, 0.0, 0.0, 1.0);
    return;
  }

  vec2 uv = op / outF;
  vec2 texSize = vec2(size);
  float aspectY = outF.y / outF.x;

  vec2 pos = uv;
  float edge = 1.0;
  if (curvature != 0) {
    pos = warpCoord(uv, aspectY);
    edge = borderMask(pos, vec2(1.0, aspectY), 1.0 / outF.x);
    if (edge <= 0.0) {
      color = vec4(0.0, 0.0, 0.0, 1.0);
      return;
    }
  }

  ivec2 maxCell = size - 1;
  ivec2 baseCell = clamp(ivec2(floor(pos * texSize)), ivec2(0), maxCell);
  bool scrollBg = (useMask == 1) && (texelFetch(mask, baseCell, 0).r == 0.0);
  vec3 fallback = scrollBg ? texelFetch(img, baseCell, 0).bgr : vec3(0.0);
  vec2 samplePos = scrollBg ? (pos + shift / texSize) : pos;

  vec2 sp = samplePos * texSize;
  vec2 fl = floor(sp);
  ivec2 c = ivec2(fl);
  vec2 dst = -((sp - fl) - vec2(0.5));

  // Fetch the 3x3 texel neighborhood for scanline reconstruction.
  vec3 t00 = fetchLinear(c + ivec2(-1, -1), maxCell, scrollBg, fallback);
  vec3 t01 = fetchLinear(c + ivec2( 0, -1), maxCell, scrollBg, fallback);
  vec3 t02 = fetchLinear(c + ivec2( 1, -1), maxCell, scrollBg, fallback);
  vec3 t10 = fetchLinear(c + ivec2(-1,  0), maxCell, scrollBg, fallback);
  vec3 t11 = fetchLinear(c,                 maxCell, scrollBg, fallback);
  vec3 t12 = fetchLinear(c + ivec2( 1,  0), maxCell, scrollBg, fallback);
  vec3 t20 = fetchLinear(c + ivec2(-1,  1), maxCell, scrollBg, fallback);
  vec3 t21 = fetchLinear(c + ivec2( 0,  1), maxCell, scrollBg, fallback);
  vec3 t22 = fetchLinear(c + ivec2( 1,  1), maxCell, scrollBg, fallback);

  // Sharp horizontal + vertical scanline reconstruction.
  vec3 hw = gaus3(dst.x, kHardPix);
  hw /= (hw.x + hw.y + hw.z);
  vec3 sw = gaus3(dst.y, kHardScan);
  vec3 row0 = t00 * hw.x + t01 * hw.y + t02 * hw.z;
  vec3 row1 = t10 * hw.x + t11 * hw.y + t12 * hw.z;
  vec3 row2 = t20 * hw.x + t21 * hw.y + t22 * hw.z;
  vec3 res = row0 * sw.x + row1 * sw.y + row2 * sw.z;

  res *= shadowMask(op) * edge;
  color = vec4(clamp(toDisplay(res), 0.0, 1.0), 1.0);
}
)";

// Simplified flat CRT filter for the bottom companion screen (412x360 / 480x360):
// - Always flat so touch hitboxes stay 1:1 edge-to-edge.
// - Sharp-bilinear upscaling eliminates uneven 1px stroke widths at non-integer
//   ratios (e.g. 480x360 -> 1280x960 on Retroid Pocket Duo).
// - Gentle 4-physical-pixel scanline grille (240 lines at 960p, 270 at 1080p)
//   avoids Moire while keeping small UI text legible and matching the top screen.
// - Subtle matching shadow mask + gentle corner vignette + unclipped 2.4 -> 2.2 gamma.
inline constexpr const char* kBottomCrtFragBody = R"(
uniform sampler2D img;
uniform ivec2 size;
uniform ivec2 outSize;
uniform ivec2 origin;
uniform ivec2 vpOrigin;
out vec4 color;

const float kScanDepth = 0.78;
const float kMaskDark = 0.78;
const float kMaskLight = 1.00;
const float kDisplayGammaInv = 1.0 / 2.2;

vec3 toLinear(vec3 c) {
  return c * c * (0.48 * c + 0.52);
}

vec3 toDisplay(vec3 c) {
  return pow(max(c, vec3(0.0)), vec3(kDisplayGammaInv));
}

vec3 fetchRgb(ivec2 cell, ivec2 maxCell) {
  return texelFetch(img, clamp(cell, ivec2(0), maxCell), 0).bgr;
}

vec3 shadowMask(vec2 pos) {
  float p = fract((pos.x + pos.y * 3.0) * 0.16666667);
  float r = step(p, 0.33333334);
  float b = step(0.66666667, p);
  float g = 1.0 - r - b;
  return vec3(kMaskDark) + vec3(r, g, b) * (kMaskLight - kMaskDark);
}

void main() {
  vec2 outF = vec2(outSize);
  vec2 op = gl_FragCoord.xy - vec2(vpOrigin);
  op.y = outF.y - op.y;
  op -= vec2(origin);
  if (op.x < 0.0 || op.y < 0.0 || op.x >= outF.x || op.y >= outF.y) {
    color = vec4(0.0, 0.0, 0.0, 1.0);
    return;
  }

  vec2 uv = op / outF;
  vec2 texSize = vec2(size);
  vec2 scale = outF / texSize;

  // Sharp-bilinear sampling keeps pixel edges crisp at non-integer ratios (2.67x).
  vec2 sp = uv * texSize - vec2(0.5);
  ivec2 b = ivec2(floor(sp));
  vec2 f = sp - vec2(b);
  vec2 sf = clamp((f - vec2(0.5)) * scale + vec2(0.5), 0.0, 1.0);

  ivec2 maxCell = size - 1;
  vec3 c00 = fetchRgb(b, maxCell);
  vec3 c10 = fetchRgb(b + ivec2(1, 0), maxCell);
  vec3 c01 = fetchRgb(b + ivec2(0, 1), maxCell);
  vec3 c11 = fetchRgb(b + ivec2(1, 1), maxCell);
  vec3 rgb = mix(mix(c00, c10, sf.x), mix(c01, c11, sf.x), sf.y);

  // Clean 4-physical-pixel scanline grille (Moire-free at 720p, 960p & 1080p).
  float ph = fract(op.y * 0.25);
  float wave = 0.5 - 0.5 * cos(ph * 6.2831853);
  float scan = 1.0 - kScanDepth * (wave * wave);

  // Subtle corner vignette for cohesive CRT glass feel without darkening controls.
  vec2 vc = uv * 2.0 - 1.0;
  float vig = 1.0 - 0.08 * dot(vc * vc, vec2(0.5));

  vec3 res = toLinear(rgb) * (scan * vig) * shadowMask(op);
  color = vec4(clamp(toDisplay(res), 0.0, 1.0), 1.0);
}
)";

}  // namespace ebt
