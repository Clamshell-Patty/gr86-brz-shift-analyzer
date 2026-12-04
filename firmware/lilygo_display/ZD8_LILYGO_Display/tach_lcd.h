#pragma once
// Tach page for the 320 x 170 LCD. The same gauge as tools/rs_gauge (phone SVG), drawn from
// coverage masks rendered on the PC (tach_lcd_assets.h). Every frame is computed from its inputs and the
// clock alone, like the SVG demo: rpm bar, five shift lights and flash, red zone (redline from oil
// temperature), shift marks and gear lines, gear and speed readout, and the Wake and Welcome animations.
// Presentation only: no CAN access, no radio, no allocation after begin().
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstddef>
#include "tach_lcd_assets.h"

namespace tach {
namespace A = tach_assets;
constexpr int W = A::kW, H = A::kH;

struct Input {
  bool on = false;             // ignition: car data arriving
  float rpm = NAN;             // x1000 rpm; NaN when missing or stale
  float speed = NAN;           // km/h; NaN when missing or stale
  char gear = 0;               // 'P' 'R' 'N' '1'..'6'; 0 = blank
  int clutch = -1;             // -1 unknown, 0 released, 1 pressed
  float oilC = NAN;            // engine oil; NaN unknown (the cold cap applies)
};

struct Rgb { float r, g, b; };
inline Rgb rgb(const uint8_t* c) { return {float(c[0]), float(c[1]), float(c[2])}; }
inline Rgb mix(Rgb a, Rgb b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
inline Rgb add(Rgb a, Rgb b, float t) { return {a.r + b.r * t, a.g + b.g * t, a.b + b.b * t}; }
inline uint16_t pack(Rgb c) {
  auto q = [](float v) { return v <= 0.f ? 0u : v >= 255.f ? 255u : unsigned(v + 0.5f); };
  const unsigned r = q(c.r), g = q(c.g), b = q(c.b);
  return uint16_t(((r & 0xf8u) << 8) | ((g & 0xfcu) << 3) | (b >> 3));
}
inline Rgb unpack(uint16_t v) { return {float((v >> 8) & 0xf8), float((v >> 3) & 0xfc), float((v << 3) & 0xf8)}; }
inline float clamp01(float x) { return x < 0.f ? 0.f : x > 1.f ? 1.f : x; }
inline float ease(float x) { x = clamp01(x); return x < 0.5f ? 4.f * x * x * x : 1.f - std::pow(-2.f * x + 2.f, 3.f) / 2.f; }
inline float easeOut(float x) { x = 1.f - clamp01(x); return 1.f - x * x * x; }

// u8 run-length code from lcd_assets.py: b < 128 -> b+1 zeros; b >= 128 -> b-127 literal bytes
inline bool rleDecode(const uint8_t* src, size_t n, uint8_t* dst, size_t count) {
  size_t i = 0, o = 0;
  while (i < n) {
    const unsigned b = src[i++];
    if (b < 128) {
      const size_t run = b + 1u;
      if (o + run > count) return false;
      std::memset(dst + o, 0, run); o += run;
    } else {
      const size_t run = b - 127u;
      if (o + run > count || i + run > n) return false;
      std::memcpy(dst + o, src + i, run); o += run; i += run;
    }
  }
  return o == count;
}

// One record per pixel that any gauge layer touches, in panel order: one sequential stream per frame.
struct Px {
  uint16_t i;          // y * W + x
  uint16_t sweep;      // rpm (x1) at which the bar edge, the wake scan and the reveal pass this pixel
  uint8_t outline, dots, digits, ready, off, red75, red40, bar, flash, blocks, ro, baredge, digit;
};

class Tach {
 public:
  using Alloc = void* (*)(size_t);
  using Release = void (*)(void*);
  // Decodes the masks once (about 0.9 MB, PSRAM on the board). The 0.6 MB decode area is released at the end.
  bool begin(Alloc alloc, Release release) {
    const size_t N = size_t(W) * H;
    struct Src { const uint8_t* data; size_t n; };
    const Src src[] = {{A::k_outline, sizeof A::k_outline}, {A::k_dots, sizeof A::k_dots}, {A::k_digits, sizeof A::k_digits},
                       {A::k_ready, sizeof A::k_ready}, {A::k_off, sizeof A::k_off}, {A::k_red75, sizeof A::k_red75},
                       {A::k_red40, sizeof A::k_red40}, {A::k_bar, sizeof A::k_bar}, {A::k_flash, sizeof A::k_flash},
                       {A::k_blocks, sizeof A::k_blocks}, {A::k_rostatic, sizeof A::k_rostatic}, {A::k_baredge, sizeof A::k_baredge}};
    constexpr int L = 12;
    uint8_t* plane = static_cast<uint8_t*>(alloc(N * L));
    atlas_ = static_cast<uint8_t*>(alloc(N));
    words_ = static_cast<uint8_t*>(alloc(N));
    if (!plane || !atlas_ || !words_) { if (plane) release(plane); return false; }
    for (int k = 0; k < L; ++k)
      if (!rleDecode(src[k].data, src[k].n, plane + N * size_t(k), N)) { release(plane); return false; }
    if (!rleDecode(A::k_atlas, sizeof A::k_atlas, atlas_, N) || !rleDecode(A::k_words, sizeof A::k_words, words_, N)) { release(plane); return false; }
    size_t count = 0;
    for (size_t i = 0; i < N; ++i) {
      bool any = false;
      for (int k = 0; k < L; ++k) any = any || plane[N * size_t(k) + i];
      count += any;
    }
    px_ = static_cast<Px*>(alloc(count * sizeof(Px)));
    if (!px_) { release(plane); return false; }
    n_ = 0;
    for (size_t i = 0; i < N; ++i) {
      uint8_t v[L];
      bool any = false;
      for (int k = 0; k < L; ++k) { v[k] = plane[N * size_t(k) + i]; any = any || v[k]; }
      if (!any) continue;
      Px& p = px_[n_++];
      p.i = uint16_t(i);
      p.outline = v[0]; p.dots = v[1]; p.digits = v[2]; p.ready = v[3]; p.off = v[4]; p.red75 = v[5]; p.red40 = v[6];
      p.bar = v[7]; p.flash = v[8]; p.blocks = v[9]; p.ro = v[10]; p.baredge = v[11]; p.digit = 0;
      const int x = int(i % W), y = int(i / W);
      for (int d = 0; d < 8; ++d) {
        const auto& b = A::kDigitBox[d];
        if (p.digits && x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1) { p.digit = uint8_t(d + 1); break; }
      }
      p.sweep = sweepAt(x, y);
    }
    release(plane);
    ready_ = true;
    return true;
  }

  void welcome(int64_t now) { anim_ = Anim::Welcome; t0_ = now; }
  void wake(int64_t now) { anim_ = Anim::Wake; t0_ = now; }
  bool ready() const { return ready_; }
  bool animating() const { return anim_ != Anim::None; }

  void draw(uint16_t* fb, const Input& in, int64_t now) {
    std::memset(fb, 0, size_t(W) * H * 2);
    if (!ready_) return;
    if (in.on && !wasOn_ && anim_ == Anim::None) wake(now);    // ignition off -> on
    wasOn_ = in.on;
    const float redline = in.oilC >= A::kWarmOilC ? A::kWarmRedline : A::kColdRedline;   // unknown oil: cold cap
    Frame f;
    f.redline = redline; f.on = in.on; f.rpm = in.rpm; f.speed = in.speed; f.gear = in.gear;
    f.flashOn = std::fmod(double(now) * A::kFlashHz * 2.0 / 1000.0, 2.0) < 1.0;
    float t = float(now - t0_) / 1000.f;
    if (anim_ == Anim::Welcome && t >= kBoot) {
      if (in.on) { anim_ = Anim::Wake; t0_ += int64_t(kBoot * 1000.f); t -= kBoot; }
      else anim_ = Anim::None;
    }
    if (anim_ == Anim::Wake && t >= kWake) anim_ = Anim::None;
    if (anim_ == Anim::Welcome) bootFrame(f, t);
    else if (anim_ == Anim::Wake) wakeFrame(f, t);
    marks(f, in, now);
    gauge(fb, f);
    if (f.scanOp > 0.f) scan(fb, f);
    if (anim_ == Anim::Welcome) bootLayers(fb, t);
    readout(fb, f);
  }

 private:
  enum class Anim { None, Welcome, Wake };
  static constexpr float kBoot = 3.1f, kWake = 3.4f, kIdle = 0.9f;
  struct Frame {
    bool on = false, flashOn = false;
    float redline = 4.f, rpm = NAN, speed = NAN;
    char gear = 0;
    float reveal = 99.f;        // pixels with sweep <= reveal (x1000 rpm) show the on look, the rest the off look
    float offOp = 1.f;          // opacity of the off look (welcome fades it in)
    float onDots = 1.f, redOp = 1.f, readyOp = 1.f;
    bool gearOff = false;       // gear in the off ink
    float gearOp = 1.f, speedOp = 1.f, kmhOp = 1.f, divK = 1.f;
    float scanR = -1.f, scanOp = 0.f;
    // shift marks
    float mark = NAN, markA = 0.f;
    float lineR[7] = {}, lineOp[7] = {};
    Rgb lineCol[7] = {};
  };

  static void pose(float r, float& x, float& y, float& phi) {
    const float f = std::fmax(0.f, std::fmin(float(A::kPoseCount - 1), r * 100.f));
    int i = int(f); if (i > A::kPoseCount - 2) i = A::kPoseCount - 2;
    const float u = f - float(i);
    x = A::kPose[i][0] + (A::kPose[i + 1][0] - A::kPose[i][0]) * u;
    y = A::kPose[i][1] + (A::kPose[i + 1][1] - A::kPose[i][1]) * u;
    phi = A::kPose[i][2] + (A::kPose[i + 1][2] - A::kPose[i][2]) * u;
  }
  // local x of pixel (x, y) in the frame of pose i: negative = behind the edge (filled, revealed)
  static float lx(int i, float X, float Y) {
    const float ph = A::kPose[i][2] * 3.14159265f / 180.f;
    return (X - A::kPose[i][0]) * std::cos(ph) + (Y - A::kPose[i][1]) * std::sin(ph);
  }
  static uint16_t sweepAt(int x, int y) {
    const float X = A::kViewX + (float(x) + 0.5f) * A::kUnit, Y = A::kViewY + (float(y) + 0.5f) * A::kUnit;
    const int last = A::kPoseCount - 1;
    if (lx(0, X, Y) < 0.f) return 0;
    int hit = -1;
    for (int i = 10; i <= last + 9 && hit < 0; i += 10) {
      const int k = i > last ? last : i;
      if (lx(k, X, Y) < 0.f) { hit = k; for (int j = k - 1; j > k - 10 && j >= 0 && lx(j, X, Y) < 0.f; --j) hit = j; }
    }
    float r;
    if (hit > 0) {
      const float a = lx(hit - 1, X, Y), b = lx(hit, X, Y);
      r = (float(hit - 1) + a / (a - b)) / 100.f;
    } else {
      r = 8.f + lx(last, X, Y) / 60.f;            // past 8 the wake scan slides on at 60 units per 1000
    }
    const float v = r * 1000.f;
    return uint16_t(v >= 65535.f ? 65535.f : v);
  }

  void wakeFrame(Frame& f, float t) {
    const float r = 8.6f * ease(t / 1.05f);
    const bool scanning = t < 1.05f;
    f.on = true;
    f.reveal = scanning ? r : 99.f;
    f.onDots = clamp01((t - 0.25f) / 0.8f);
    f.redOp = clamp01((t - 1.0f) / 0.3f);
    if (t < 1.25f) f.rpm = 0.f;
    else if (t < 2.05f) f.rpm = 8.f * easeOut((t - 1.25f) / 0.8f);
    else if (t < 2.95f) f.rpm = 8.f + (kIdle - 8.f) * ease((t - 2.05f) / 0.9f);
    else f.rpm = f.rpm == f.rpm ? f.rpm : kIdle;   // hand over to the live rpm at the end
    f.readyOp = clamp01((t - 3.0f) / 0.4f);
    f.gearOff = t < 2.8f;
    f.divK = t < 2.8f ? 0.f : easeOut((t - 2.8f) / 0.45f);
    f.speedOp = t < 2.8f ? 0.f : clamp01((t - 2.9f) / 0.35f);
    f.kmhOp = t < 2.8f ? 0.f : clamp01((t - 2.95f) / 0.35f);
    f.scanR = r;
    f.scanOp = (t > 0.02f && t < 1.12f) ? (t < 0.9f ? 1.f : clamp01((1.12f - t) / 0.22f)) : 0.f;
  }
  void bootFrame(Frame& f, float t) {
    f.on = false; f.rpm = 0.f;
    f.reveal = -1.f;
    f.offOp = easeOut((t - 1.45f) / 0.55f);
    f.gearOff = true; f.gearOp = f.offOp;
    f.readyOp = 0.f;
  }

  // shift marks, as shiftmark.js
  void marks(Frame& f, const Input& in, int64_t now) {
    const bool live = anim_ == Anim::None && f.on && f.rpm == f.rpm;
    const bool clutch = live && in.clutch == 1;
    const int gear = (in.gear >= '1' && in.gear <= '6') ? in.gear - '0' : 0;
    if (!live) { mark_ = NAN; relT_ = -1; sClutch_ = false; from_ = 0; return; }
    if (clutch && !sClutch_) { mark_ = f.rpm; relT_ = -1; if (gear) from_ = gear; }
    if (!clutch && sClutch_) relT_ = now;
    if (!clutch && gear) from_ = gear;
    sClutch_ = clutch;
    float a = 1.f;
    if (relT_ >= 0) { a = 1.f - float(now - relT_) / A::kFadeMs; if (a <= 0.f) { mark_ = NAN; relT_ = -1; a = 0.f; } }
    f.mark = mark_; f.markA = a;
    const float kmh = f.speed == f.speed ? f.speed : 0.f;
    const int g0 = clutch ? from_ : gear;
    for (int g = 1; g <= 6; ++g) {
      const float r = kmh * A::kRpmPerKmh[g] / 1000.f;
      const bool inRange = g0 && kmh >= A::kMinKmh && g != g0 && r > 0.3f && r < 8.0f;
      f.lineOp[g] = (inRange && (clutch || g == g0 - 1)) ? (clutch ? A::kClutchOp : A::kNextOp) : 0.f;
      f.lineR[g] = r;
      f.lineCol[g] = g < g0 ? (r > A::kRedAt ? rgb(A::kRed) : r > A::kYellowAt ? rgb(A::kYellow) : Rgb{255, 255, 255}) : rgb(A::kUp);
    }
  }

  void gauge(uint16_t* fb, const Frame& f) const {
    const Rgb white{255, 255, 255}, offInk = rgb(A::kOffInk), red = rgb(A::kRed), black{0, 0, 0};
    const bool barOn = f.on && f.rpm == f.rpm && f.rpm > 0.05f;
    const float rpm = f.rpm == f.rpm ? f.rpm * 1000.f : 0.f;
    bool lit[5]; int nLit = 0;
    for (int k = 0; k < 5; ++k) { lit[k] = barOn && f.rpm >= f.redline - A::kBlockAt[k]; nLit += lit[k]; }
    const bool flash = nLit == 5 && f.flashOn;
    const bool warm = f.redline > 5.f;
    const float inv = 1.f / 255.f, K = A::kRpmPerPx, reveal = f.reveal * 1000.f;
    const bool markOn = f.mark == f.mark && f.markA > 0.f;
    const float mark = f.mark * 1000.f;
    for (int n = 0; n < n_; ++n) {
      const Px& p = px_[n];
      const bool onLook = f.on && float(p.sweep) <= reveal;
      Rgb c{0, 0, 0};
      if (onLook) {
        c = add(c, white, (p.outline + p.dots * f.onDots) * inv);
        const bool r = p.digit && f.redline < float(p.digit);
        c = add(c, r ? red : white, p.digits * inv);
        c = add(c, white, p.ready * inv * f.readyOp);
      } else if (f.offOp > 0.f) {
        c = add(c, offInk, (p.outline + p.dots + p.digits + p.off) * inv * f.offOp);
      }
      if (onLook && (p.bar | p.blocks | p.flash)) {
        const int bk = p.blocks >> 5;
        const float bA = (p.blocks & 31) / 31.f, barA = p.bar * inv;
        if (bk && lit[bk - 1]) c = mix(c, rgb(A::kBlockRgb[bk - 1]), A::kBlockOpacity * bA);
        if (flash) c = mix(c, red, p.flash * inv);
        float cov = 0.f;
        if (barOn) cov = barA * clamp01((rpm - float(p.sweep)) / K + 0.5f);
        // The ghost is a faint fill with a thin white outline (the
        // bar's one-pixel rim and a thin line at the mark); the white bar covers the shift lights, no tint.
        if (markOn && p.bar) {
          const float span = clamp01((mark - float(p.sweep)) / K + 0.5f), past = clamp01((rpm - float(p.sweep)) / K + 0.5f);
          const float g = barA * span - cov;
          if (g > 0.f && rpm < mark) {
            c = mix(c, white, g * A::kGhost * f.markA);
            c = mix(c, white, p.baredge * inv * span * (1.f - past) * A::kGhostLine * f.markA);
          }
          const float d = std::fabs(float(p.sweep) - mark) / K;
          c = mix(c, white, barA * clamp01(1.f - d) * A::kGhostLine * f.markA);       // thin white mark line
          c = mix(c, white, cov);
          c = mix(c, black, barA * clamp01(0.9f + 0.5f - d) * cov * f.markA);        // black mark on the bar (blip)
        } else {
          c = mix(c, white, cov);
        }
        for (int g = 1; g <= 6; ++g) {
          if (f.lineOp[g] <= 0.f || !p.bar) continue;
          const float l = barA * clamp01(0.6f + 0.5f - std::fabs(float(p.sweep) - f.lineR[g] * 1000.f) / K);
          if (l > 0.f) c = mix(c, f.lineCol[g], l * f.lineOp[g]);
        }
      }
      if (onLook) {
        const uint8_t z = warm ? p.red75 : p.red40;
        if (z) c = mix(c, red, z * inv * f.redOp);
        if (p.ro) c = add(c, white, p.ro * inv * readoutStatic(p.i, f));
      }
      fb[p.i] = pack(c);
    }
  }
  // the static readout mask holds the divider (scaled from the centre in the wake) and km/h
  static float readoutStatic(uint16_t i, const Frame& f) {
    const int x = i % W, y = i / W;
    const float dy = (443.f - A::kViewY) / A::kUnit;
    if (std::fabs(float(y) + 0.5f - dy) < 2.f) {
      const float cx = (A::kReadoutCx - A::kViewX) / A::kUnit, half = (A::kDivX1 - A::kDivX0) / 2.f / A::kUnit + 1.f;
      return std::fabs(float(x) + 0.5f - cx) <= half * f.divK ? 1.f : 0.f;
    }
    return f.speed == f.speed ? f.kmhOp : 0.f;
  }

  void scan(uint16_t* fb, const Frame& f) const {
    float px, py, ph;
    pose(std::fmin(8.f, f.scanR), px, py, ph);
    const float a = ph * 3.14159265f / 180.f, ca = std::cos(a), sa = std::sin(a), shift = std::fmax(0.f, f.scanR - 8.f) * 60.f;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
      const float X = A::kViewX + (float(x) + 0.5f) * A::kUnit - px, Y = A::kViewY + (float(y) + 0.5f) * A::kUnit - py;
      const float u = (X * ca + Y * sa - shift) / A::kUnit, v = -X * sa + Y * ca;   // u in pixels, v in units
      if (std::fabs(u) > 7.f || v < -40.f || v > 135.f) continue;
      const float along = clamp01((v + 14.f) / 6.f) * clamp01((108.f - v) / 6.f);
      const float core = clamp01(0.8f + 0.5f - std::fabs(u)) * along;
      const float glow = 0.55f * std::exp(-u * u / 7.f) * clamp01((v + 40.f) / 26.f) * clamp01((135.f - v) / 27.f);
      const float k = clamp01(core + glow) * f.scanOp;
      if (k <= 0.f) continue;
      uint16_t& o = fb[y * W + x];
      o = pack(mix(unpack(o), Rgb{255, 255, 255}, k));
    }
  }

  // welcome: dot grid, hairlines from the rail's knee, the outline traced, system check and progress bar
  void bootLayers(uint16_t* fb, float t) const {
    const float out = clamp01((kBoot - t) / 0.55f), fill = easeOut((t - 1.45f) / 0.55f);
    const Rgb white{255, 255, 255};
    auto blend = [&](int x, int y, Rgb c, float k) {
      if (x < 0 || y < 0 || x >= W || y >= H || k <= 0.f) return;
      uint16_t& o = fb[y * W + x]; o = pack(mix(unpack(o), c, clamp01(k)));
    };
    const float grid = std::fmin(clamp01(t / 0.5f), out) * 0.22f;
    if (grid > 0.f) for (float Y = 23.f; Y < 650.f; Y += 16.f) for (float X = 58.f; X < 1250.f; X += 16.f) {
      const float u = (X - 50.f) / 1200.f - 0.5f, v = (Y - 15.f) / 630.f - 0.45f;
      const float fade = clamp01(1.f - std::sqrt(u * u + v * v) / 0.6f);
      blend(int((X - A::kViewX) / A::kUnit), int((Y - A::kViewY) / A::kUnit), white, grid * fade);
    }
    const float g = easeOut((t - 0.15f) / 0.6f), hair = out * (1.f - 0.5f * fill) * 0.28f;
    if (hair > 0.f && g > 0.f) {
      const float kx = (A::kKneeX - A::kViewX) / A::kUnit - 0.5f, ky = (A::kKneeY - A::kViewY) / A::kUnit - 0.5f;
      const float hx = 1400.f * g / A::kUnit, dl = 900.f * g / A::kUnit;
      for (int x = int(kx - hx); x <= int(kx + hx); ++x) {
        const float fy = ky - std::floor(ky);
        blend(x, int(std::floor(ky)), white, hair * (1.f - fy)); blend(x, int(std::floor(ky)) + 1, white, hair * fy);
      }
      for (float s = -dl; s <= dl; s += 0.5f) {
        const float X = kx + A::kDiagDx * s, Y = ky + A::kDiagDy * s, fx = X - std::floor(X);
        blend(int(std::floor(X)), int(std::lround(Y)), white, hair * 0.5f * (1.f - fx));
        blend(int(std::floor(X)) + 1, int(std::lround(Y)), white, hair * 0.5f * fx);
      }
    }
    const float traceOp = 1.f - 0.85f * clamp01((t - 1.6f) / 0.5f);
    for (int n = 0; n < A::kTraceCount; ++n) {
      const auto& e = A::kTrace[n];
      const int path = e.pathCov >> 6;
      const float p = ease((t - 0.5f - float(path) * 0.15f) / 1.0f);
      if (p <= 0.f || float(e.frac) / 255.f > p) continue;
      blend(e.i % W, e.i / W, white, float(e.pathCov & 63) / 63.f * traceOp);
    }
    float op[A::kItemCount];
    op[0] = op[1] = std::fmin(clamp01((t - 0.3f) / 0.35f), out);
    for (int i = 0; i < A::kLogLines; ++i) {
      const float t0 = 0.7f + float(i) * 0.26f;
      op[2 + 2 * i] = clamp01((t - t0) / 0.12f) * out;
      op[3 + 2 * i] = clamp01((t - t0 - 0.18f) / 0.06f) * out;
    }
    const int step = 2 + 2 * A::kLogLines;
    op[step] = out; op[step + 1] = t > 2.45f ? 0.f : out; op[step + 2] = t > 2.45f ? out : 0.f;
    for (int k = 0; k < A::kItemCount; ++k) {
      if (op[k] <= 0.f) continue;
      const auto& b = A::kItems[k];
      const int dy = k == step + 2 ? A::kReadyDy : 0;
      const Rgb c{float(b.r), float(b.g), float(b.b)};
      for (int y = b.y0; y <= b.y1; ++y) for (int x = b.x0; x <= b.x1; ++x) {
        if (x < 0 || y < 0 || x >= W || y >= H) continue;
        const uint8_t w = words_[y * W + x];
        if (w) blend(x, y - dy, c, w / 255.f * op[k]);
      }
    }
    const float done = clamp01((t - 0.7f) / (0.26f * float(A::kLogLines) + 0.2f));
    const float x0 = (A::kLogBarX0 - A::kViewX) / A::kUnit, x1 = (A::kLogBarX1 - A::kViewX) / A::kUnit;
    const int by = int((A::kLogBarY - A::kViewY) / A::kUnit);
    const float fillTo = x0 + (x1 - x0) * easeOut(done);
    for (int x = int(x0); x <= int(x1); ++x) {
      blend(x, by, Rgb{0x15, 0x17, 0x19}, out);
      if (float(x) + 1.f <= fillTo) blend(x, by, white, out);
      else if (float(x) < fillTo) blend(x, by, white, out * (fillTo - float(x)));
    }
  }

  void glyph(uint16_t* fb, char c, int role, float x, float yTop, Rgb col, float op) const {
    if (op <= 0.f) return;
    for (int k = 0; k < A::kGlyphCount; ++k) {
      const auto& g = A::kGlyphs[k];
      if (g.c != c || g.role != role) continue;
      const int ox = int(std::lround((x - A::kViewX) / A::kUnit)) - 1, oy = int(std::lround((yTop - A::kViewY) / A::kUnit)) - 1;
      for (int v = 0; v < g.ch; ++v) for (int u = 0; u < g.cw; ++u) {
        const uint8_t a = atlas_[(g.ay + v) * W + g.ax + u];
        const int X = ox + u, Y = oy + v;
        if (!a || X < 0 || Y < 0 || X >= W || Y >= H) continue;
        uint16_t& o = fb[Y * W + X]; o = pack(mix(unpack(o), col, a / 255.f * op));
      }
      return;
    }
  }
  float width(const char* s, int role, float gap) const {
    float w = 0.f; int n = 0;
    for (; *s; ++s) for (int k = 0; k < A::kGlyphCount; ++k)
      if (A::kGlyphs[k].c == *s && A::kGlyphs[k].role == role) { w += A::kGlyphs[k].w; ++n; break; }
    return w + gap * float(n > 1 ? n - 1 : 0);
  }
  void run(uint16_t* fb, const char* s, int role, float gap, float top, Rgb col, float op) const {
    float x = A::kReadoutCx - width(s, role, gap) / 2.f;
    if (s[0] && !s[1]) for (int k = 0; k < A::kGlyphCount; ++k)
      if (A::kGlyphs[k].c == s[0] && A::kGlyphs[k].role == role) { x += A::kGlyphs[k].ox; break; }
    for (; *s; ++s) for (int k = 0; k < A::kGlyphCount; ++k) {
      const auto& g = A::kGlyphs[k];
      if (g.c != *s || g.role != role) continue;
      glyph(fb, *s, role, x, top, col, op); x += g.w + gap; break;
    }
  }
  // big-gear style: the gear on top (orange R), the speed below; with the ignition off only the gear, in the off ink
  void readout(uint16_t* fb, const Frame& f) const {
    const Rgb white{255, 255, 255};
    if (f.gear) {
      const char s[2] = {f.gear, 0};
      const Rgb col = f.gearOff || !f.on ? rgb(A::kOffInk) : f.gear == 'R' ? rgb(A::kOrange) : white;
      run(fb, s, 0, A::kGearGap, A::kGearTop, col, f.gearOp);
    }
    if (f.on && f.speed == f.speed && f.speedOp > 0.f) {
      char s[4]; int v = int(std::lround(f.speed)); if (v < 0) v = 0; if (v > 999) v = 999;
      int n = 0; if (v >= 100) s[n++] = char('0' + v / 100); if (v >= 10) s[n++] = char('0' + v / 10 % 10); s[n++] = char('0' + v % 10); s[n] = 0;
      run(fb, s, 1, A::kSpeedGap, A::kSpeedTop, white, f.speedOp);
    }
  }

  Px* px_ = nullptr; int n_ = 0;
  uint8_t* atlas_ = nullptr; uint8_t* words_ = nullptr;
  bool ready_ = false, wasOn_ = false;
  Anim anim_ = Anim::None; int64_t t0_ = 0;
  float mark_ = NAN; int64_t relT_ = -1; bool sClutch_ = false; int from_ = 0;
};
}  // namespace tach
