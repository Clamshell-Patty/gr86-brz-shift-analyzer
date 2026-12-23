#pragma once

// ZD8 LILYGO Alcy2 page (v0.5.25): anime gauge with per-pose blinking, procedural sprite animations,
// heel-and-toe Paper Mario spin, CAN 0x13B G-meter (0.4 g deadzone), ABS/TC boxes, EyeSight BRAKE alert and boot splash,
// Ribbon edition colour palette
// (Ribbon edition palette).
//
// Pure software renderer for the 320 x 170 RGB565 framebuffer, like lilygo_pages.h:
// no Arduino, no heap, bounds-checked pixel writes. Brain turns the model's screen into
// what she shows (pose, blink, animation, G-sway, effects, her line, the shift card); draw() paints one frame.
//
// Data policy, as the Overview: values only while the link is Live or Loss and the value
// is plausible, otherwise "--"; never a silent zero. The shift card is the RAIJIN
// scorer's own result (rank and rpm gap), shown for 2.8 s after it is sealed.

#include "lilygo_pages.h"
#include "anime_assets.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace anime {
using raijin::Time;

// Order = the sprite files 01..13, 14, 16 (tools/alcy2/anime_lcd_assets.py POSES).
enum class Mood { Normal, Happy, Cheer, Okay, Ouch, Focus, Shift, Worried, Pout, Cold, Lost, Sleepy, Welcome, Excited, Overload };
enum Fx : uint8_t { FxSweat = 1, FxQuestion = 2, FxBang = 4, FxAnger = 8, FxSparkle = 16, FxZzz = 32, FxGloom = 64 };
enum Anim : uint8_t { AnimNone = 0, AnimPaperSpin = 1, AnimShake = 2, AnimHop = 3, AnimPop = 4, AnimTilt = 5 };

inline uint8_t moodFx(Mood m) {
  switch (m) {
    case Mood::Cheer: case Mood::Welcome: return FxSparkle;
    case Mood::Okay: case Mood::Worried: return FxSweat;
    case Mood::Ouch: return FxGloom;
    case Mood::Shift: case Mood::Excited: return FxBang;
    case Mood::Pout: return FxAnger;
    case Mood::Lost: return FxSweat | FxQuestion;
    case Mood::Sleepy: return FxZzz;
    default: return 0;
  }
}
inline const char* moodName(Mood m) {
  static const char* const n[] = {"normal", "happy", "cheer", "okay", "ouch", "focus", "shift", "worried", "pout", "cold", "lost", "sleepy", "welcome", "excited", "overload"};
  return n[int(m)];
}

// Colour board gauge palette, RGB565 (Ribbon edition palette).
constexpr uint16_t rgb(unsigned r, unsigned g, unsigned b) { return uint16_t(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)); }
const uint16_t kBg = rgb(0x08, 0x08, 0x0a), kPanel = rgb(0x12, 0x11, 0x16), kDivider = rgb(0x2e, 0x2b, 0x35);
const uint16_t kInk = rgb(0xff, 0xff, 0xff), kSoft = rgb(0xcd, 0xc6, 0xd6), kLabel = rgb(0x8d, 0x86, 0xa0);
const uint16_t kAccent = rgb(0xff, 0xc8, 0x1e), kGood = rgb(0x3d, 0xdc, 0x84), kCold = rgb(0x2f, 0x7b, 0xf5);
const uint16_t kHot = rgb(0xe5, 0x32, 0x3f), kAmber = rgb(0xf5, 0xb8, 0x2e), kLine = rgb(0x2b, 0x25, 0x30);
const uint16_t kHatch = rgb(0x5a, 0x1a, 0x22), kSweat = rgb(0xa9, 0xdd, 0xff), kSweatLine = rgb(0x1f, 0x5f, 0x9a);
const uint16_t kAnger = rgb(0xff, 0x2e, 0x4a), kZzz = rgb(0xb9, 0xc4, 0xff), kGloom = rgb(0x2b, 0x3a, 0x8a), kBlack = rgb(0x11, 0x11, 0x11);

struct Card { bool on = false, heelToe = false; int from = 0, to = 0, gap = 0; raijin::Rank rank = raijin::Rank::NoScore; };
struct Frame {
  Mood mood = Mood::Normal; uint8_t fx = 0; const char* say = nullptr; uint16_t sayColor = kAccent; Card card{};
  bool live = false, blink = false, shiftResult = false, revExcited = false, downClutch = false, fuelSlosh = false;
  uint8_t animKind = AnimNone; float animU = 0.0f, latG = 0.0f, longG = 0.0f;
  uint8_t bootPhase = 0; float bootU = 0.0f, bootAngleDeg = 0.0f; // 1=blank, 2=random-angle Hi!, 3=gauges+slide-in
  Time now = 0;
  double rpm = NAN, speed = NAN, oil = NAN, cool = NAN, fuel = NAN, air = NAN, clutch = NAN, brake = NAN, throttle = NAN;
  char gear = '-'; bool gearDim = false;
};

inline uint16_t rankColour(raijin::Rank r) {
  switch (r) {
    case raijin::Rank::Perfect: return kAccent;
    case raijin::Rank::Great: return kGood;
    case raijin::Rank::Good: return kSoft;
    default: return kHot;
  }
}
// The RPM limit, as the Overview: 4000 until the oil is warm (80 C), then 7500.
inline bool oilCold(double oil) { return !std::isfinite(oil) || oil < 80.0; }
inline double limitOf(double oil) { return oilCold(oil) ? 4000.0 : 7500.0; }

// What she shows, in priority order: link lost, a fresh shift result, welcome, clutch in while braking
// (downshift / heel-and-toe), warm 7000+ SHIFT!!, cold oil >4000 pout, heavy G (>0.4 g), warm 6000+/5000+,
// cold oil, low fuel, parked, normal.
class Brain {
  bool wasFresh = false, wasRevExcited = false;
  bool prevClutch = false, sawBrakeInClutch = false, sawBlipWhileBraking = false, lastShiftHeelToe = false;
  Time welcomeUntil = -1, cardUntil = -1, lastSealed = raijin::missingTime, stillSince = -1;
  Time absUntil = -1, tcUntil = -1;
  Time lastNow = raijin::missingTime, clutchReleasedAt = raijin::missingTime;
  Time blinkUntil = -1, nextBlink = -1, doubleBlinkAt = -1;
  uint32_t rng = 0x9e3779b9u;
  uint8_t animKind = AnimNone; Time animStart = 0, animDur = 0;
  Time bootStart = -1; float bootAngleDeg = 0.0f;
  float physLat = 0.0f, physLon = 0.0f, velLat = 0.0f, velLon = 0.0f;
  Card card{};

  uint32_t nextRand() { rng = rng * 1664525u + 1013904223u; return rng; }
  void startAnim(uint8_t kind, Time now, Time dur) { animKind = kind; animStart = now; animDur = dur; }

public:
  void reset() {
    wasFresh = false; wasRevExcited = false;
    prevClutch = false; sawBrakeInClutch = false; sawBlipWhileBraking = false; lastShiftHeelToe = false;
    welcomeUntil = -1; cardUntil = -1; lastSealed = raijin::missingTime; stillSince = -1;
    absUntil = -1; tcUntil = -1;
    lastNow = raijin::missingTime; clutchReleasedAt = raijin::missingTime;
    blinkUntil = -1; nextBlink = -1; doubleBlinkAt = -1;
    animKind = AnimNone; animStart = 0; animDur = 0;
    bootStart = -1;
    physLat = physLon = velLat = velLon = 0.0f;
    card = {};
  }
  void startBoot(Time now, uint32_t seed) {
    bootStart = now;
    rng ^= seed * 0x9e3779b9u + 0x7f4a7c15u;
    bootAngleDeg = float(nextRand() % 360u);
  }
  void welcome(Time now) { welcomeUntil = now + 3000; startAnim(AnimHop, now, 550); }
  Frame update(const raijin::Screen& s, double fuelL, double airC, double rawLatG = NAN, double rawLongG = NAN,
               bool absActive = false, bool tcActive = false, bool fuelSlosh = false) {
    using namespace lilygo_ui::detail;
    if (lastNow != raijin::missingTime && s.now < lastNow) reset();
    if (absActive) absUntil = s.now + 1200;
    if (tcActive) tcUntil = s.now + 1200;
    const raijin::View& v = s.view;
    Frame f;
    f.now = s.now;
    const float dt = (lastNow == raijin::missingTime) ? 0.05f
      : float(std::fmax(0.0, std::fmin(0.1, double(s.now - lastNow) / 1000.0)));
    lastNow = s.now;
    f.live = linkFresh(v.link);
    f.fuelSlosh = fuelSlosh && f.live;
    if (f.live) {
      if (plausible(v.rpm, 0.0, 9000.0)) f.rpm = v.rpm;
      if (plausible(v.speed, 0.0, 400.0)) f.speed = v.speed;
      if (plausible(v.oil, -40.0, 200.0)) f.oil = v.oil;
      if (plausible(v.cool, -40.0, 200.0)) f.cool = v.cool;
      if (plausible(fuelL, 0.0, 100.0)) f.fuel = fuelL;
      if (plausible(airC, -40.0, 100.0)) f.air = airC;
      if (v.clutch >= 0) f.clutch = v.clutch;
      if (plausible(v.kpa, -100.0, 20000.0)) f.brake = std::fmin(1.0, std::fmax(0.0, v.kpa / 7500.0));
      if (plausible(v.pedal, 0.0, 100.0)) f.throttle = v.pedal / 100.0;
      const char g = gearOf(s);
      f.gear = g == 'N' ? ' ' : g;   // the Overview rule: blank in neutral and between gears
      f.gearDim = v.dim;
    }
    if (f.live && !wasFresh) { welcomeUntil = s.now + 3000; startAnim(AnimHop, s.now, 550); }
    wasFresh = f.live;

    // Track heel-and-toe (brake + throttle blip during clutch-in) across clutch release until shift seals.
    const bool clutchIn = f.live && f.clutch == 1.0;
    if (clutchIn) {
      if (!prevClutch) { sawBrakeInClutch = false; sawBlipWhileBraking = false; }
      if (std::isfinite(f.brake) && f.brake > 0.08) {
        sawBrakeInClutch = true;
        if (std::isfinite(f.throttle) && f.throttle > 0.12) sawBlipWhileBraking = true;
      }
    } else if (prevClutch) {
      lastShiftHeelToe = sawBrakeInClutch && sawBlipWhileBraking;
      clutchReleasedAt = s.now;
    }
    prevClutch = clutchIn;

    // A new sealed result from the scorer
    const auto& o = s.overlay;
    if (o.sealedAt != raijin::missingTime && o.sealedAt != lastSealed) {
      lastSealed = o.sealedAt;
      if (o.rec.sealed && o.rec.rank != raijin::Rank::NoScore) {
        card.on = true; card.from = o.rec.from; card.to = o.rec.to; card.rank = o.rec.rank;
        card.gap = int(std::lround(o.rec.gap));
        const bool ht = o.rec.to < o.rec.from && lastShiftHeelToe
          && clutchReleasedAt != raijin::missingTime && (s.now - clutchReleasedAt <= 1500)
          && (o.rec.rank == raijin::Rank::Perfect || o.rec.rank == raijin::Rank::Great);
        card.heelToe = ht;
        lastShiftHeelToe = false;
        cardUntil = s.now + 2800;
        if (ht) startAnim(AnimPaperSpin, s.now, 950);
        else if (o.rec.rank == raijin::Rank::Miss || o.rec.rank == raijin::Rank::OverRev) startAnim(AnimShake, s.now, 650);
        else if (o.rec.rank == raijin::Rank::Perfect || o.rec.rank == raijin::Rank::Great) startAnim(AnimHop, s.now, 550);
        else if (o.rec.rank == raijin::Rank::Good) startAnim(AnimTilt, s.now, 500);
      }
    }

    const bool parked = std::isfinite(f.speed) && f.speed < 1.0 && std::isfinite(f.rpm) && f.rpm < 1100.0;
    if (parked) { if (stillSince < 0) stillSince = s.now; } else stillSince = -1;
    const double lim = limitOf(f.oil);

    // Rising edge of warm 7000+ rpm triggers a quick zoom-pop
    const bool revEx = f.live && std::isfinite(f.rpm) && !oilCold(f.oil) && f.rpm >= 7000.0;
    if (revEx && !wasRevExcited) startAnim(AnimPop, s.now, 350);
    wasRevExcited = revEx;

    // 2-axis G-meter with strict 0.4 g deadzone and 2nd-order spring-damper
    const bool hasG = f.live && std::isfinite(rawLatG) && std::isfinite(rawLongG);
    const float gMag = hasG ? std::hypot(float(rawLatG), float(rawLongG)) : 0.0f;
    float tgtLat = 0.0f, tgtLon = 0.0f;
    if (gMag > 0.40f) {
      const float eff = std::fmin(1.2f, (gMag - 0.40f) * 1.45f) / gMag;
      tgtLat = float(rawLatG) * eff;
      tgtLon = float(rawLongG) * eff;
    }
    {
      const float omega = 15.0f, zeta = 0.68f, sdt = dt / 4.0f;
      for (int i = 0; i < 4; ++i) {
        velLat += (omega * omega * (tgtLat - physLat) - 2.0f * zeta * omega * velLat) * sdt;
        physLat += velLat * sdt;
        velLon += (omega * omega * (tgtLon - physLon) - 2.0f * zeta * omega * velLon) * sdt;
        physLon += velLon * sdt;
      }
      if (tgtLat == 0.0f && tgtLon == 0.0f && std::hypot(physLat, physLon) < 0.004f && std::hypot(velLat, velLon) < 0.01f) {
        physLat = physLon = velLat = velLon = 0.0f;
      }
    }
    f.latG = physLat;
    f.longG = physLon;

    auto set = [&](Mood m, const char* say, uint16_t col = kAccent) { f.mood = m; f.say = say; f.sayColor = col; };
    if (v.link == raijin::Link::Lost) set(Mood::Lost, "Can't hear the car...");
    else if (v.link == raijin::Link::Wait) set(Mood::Sleepy, "Zzz... car's off");
    else if (s.now < absUntil) set(Mood::Ouch, "ABS!!", kCold);
    else if (s.now < tcUntil) set(Mood::Worried, "TC!!", rgb(0xff, 0x80, 0x00));
    else if (s.now < cardUntil && card.on) {
      f.card = card;
      f.shiftResult = true;
      switch (card.rank) {
        case raijin::Rank::Perfect: set(Mood::Cheer, nullptr); break;
        case raijin::Rank::Great: set(Mood::Happy, nullptr); break;
        case raijin::Rank::Good: set(Mood::Okay, nullptr); break;
        default: set(Mood::Ouch, nullptr); break;
      }
    }
    else if (s.now < welcomeUntil) set(Mood::Welcome, "Ohayo~! Let's drive!");
    else if (!f.live) set(Mood::Worried, "Hmm... no data");
    else if (f.clutch == 1.0 && std::isfinite(f.brake) && f.brake > 0.08) {
      f.downClutch = true;
      set(Mood::Worried, sawBlipWhileBraking ? "Heel-toe! Blip it!" : "Blip it! Blip it!");
    }
    // Warm oil RPM poses: worried 5000+, overload 6000+, excited with SHIFT!! 7000+.
    else if (revEx) { f.revExcited = true; set(Mood::Excited, "SHIFT!!"); }
    else if (std::isfinite(f.rpm) && oilCold(f.oil) && std::isfinite(f.oil) && f.rpm > lim) set(Mood::Pout, "I'm still cold!");
    else if (gMag > 0.40f) {
      const float aLon = std::fabs(float(rawLongG)), aLat = std::fabs(float(rawLatG));
      if (aLon >= aLat) {
        if (rawLongG >= 0.40) set(Mood::Excited, rawLongG >= 0.65 ? "Full send!!" : nullptr);
        else set(Mood::Ouch, rawLongG <= -0.65 ? "Whoa! Brakes!" : nullptr);
      } else {
        if (aLat >= 0.65f) set(Mood::Overload, aLat >= 0.85f ? "Too fast!!" : nullptr);
        else set(Mood::Worried, nullptr);
      }
    }
    else if (std::isfinite(f.rpm) && !oilCold(f.oil) && f.rpm >= 6000.0) set(Mood::Overload, nullptr);
    else if (std::isfinite(f.rpm) && !oilCold(f.oil) && f.rpm >= 5000.0) set(Mood::Worried, nullptr);
    else if (std::isfinite(f.oil) && oilCold(f.oil)) set(Mood::Cold, "Warm me up~ under 4000 pls");
    else if (std::isfinite(f.fuel) && f.fuel < 8.0) set(Mood::Worried, "Bingo fuel?");
    else if (stillSince >= 0 && s.now - stillSince > 8000) set(Mood::Sleepy, nullptr);

    // One-shot animation progress
    if (animKind != AnimNone) {
      if (s.now >= animStart + animDur) animKind = AnimNone;
      else if (s.now >= animStart && animDur > 0) {
        f.animKind = animKind;
        f.animU = float(s.now - animStart) / float(animDur);
      }
    }

    // Per-pose blink timer (140 ms every 2.6-5.2 s, with 18% chance of quick double-blink)
    if (nextBlink < 0) {
      nextBlink = s.now + 2000 + Time(nextRand() % 2000u);
    } else if (s.now >= nextBlink) {
      blinkUntil = s.now + 140;
      doubleBlinkAt = ((nextRand() % 100u) < 18u) ? (s.now + 250) : -1;
      nextBlink = s.now + 2600 + Time(nextRand() % 2600u);
    }
    if (doubleBlinkAt >= 0 && s.now >= doubleBlinkAt) {
      blinkUntil = s.now + 130;
      doubleBlinkAt = -1;
    }
    f.blink = (s.now < blinkUntil) && (anime_assets::kBlinks[int(f.mood)].runs != nullptr);

    f.fx = moodFx(f.mood);
    if (bootStart >= 0) {
      const Time bt = s.now - bootStart;
      if (bt < 0 || bt >= 3550) {
        bootStart = -1;
      } else {
        f.bootAngleDeg = bootAngleDeg;
        if (bt < 300) { f.bootPhase = 1; f.bootU = float(bt) / 300.0f; }
        else if (bt < 2650) { f.bootPhase = 2; f.bootU = float(bt - 300) / 2350.0f; }
        else { f.bootPhase = 3; f.bootU = float(bt - 2650) / 900.0f; }
      }
    }
    return f;
  }
};

namespace draw_detail {
using lilygo_ui::detail::put;
using lilygo_ui::detail::fill;
using lilygo_ui::detail::fillAlpha;
using lilygo_ui::detail::fillConvex;
using lilygo_ui::detail::disc;
using lilygo_ui::detail::Pt;
using anime_assets::Font;
using anime_assets::Glyph;
const int kW = 320, kH = 170;

inline const Glyph* find(const Font& f, char c) {
  for (unsigned i = 0; i < f.count; ++i) if (f.glyphs[i].code == uint16_t(uint8_t(c))) return &f.glyphs[i];
  return nullptr;
}
inline int width(const Font& f, const char* s) {
  int w = 0;
  for (int i = 0; s[i] && i < 64; ++i) { const Glyph* g = find(f, s[i]); if (g) w += g->adv; }
  return w;
}
inline void glyph(uint16_t* px, int x, int base, const Font& f, const Glyph& g, uint16_t c) {
  const uint8_t* d = f.data + g.offset;
  const int n = int(g.w) * int(g.h);
  int i = 0;
  while (i < n) {
    const uint8_t b = *d++;
    const unsigned a = b >> 4;
    const int run = (b & 15) + 1;
    if (a) for (int k = 0; k < run && i + k < n; ++k) put(px, x + g.x + (i + k) % g.w, base + g.y + (i + k) / g.w, c, a * 17u);
    i += run;
  }
}
// align: 0 left, 1 centre, 2 right. Returns the x after the text.
inline int text(uint16_t* px, int x, int base, const Font& f, const char* s, uint16_t c, int align = 0) {
  if (!s) return x;
  if (align == 1) x -= width(f, s) / 2; else if (align == 2) x -= width(f, s);
  for (int i = 0; s[i] && i < 64; ++i) {
    const Glyph* g = find(f, s[i]);
    if (!g) continue;
    glyph(px, x, base, f, *g, c);
    x += g->adv;
  }
  return x;
}
inline void outlined(uint16_t* px, int x, int base, const Font& f, const char* s, uint16_t c, uint16_t line, int align) {
  static const int d[8][2] = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
  for (const auto& o : d) text(px, x + o[0], base + o[1], f, s, line, align);
  text(px, x, base, f, s, c, align);
}

// 2x3 affine matrix: [a c tx; b d ty]
struct Mat { float a, b, c, d, tx, ty; };
inline Mat matMul(const Mat& A, const Mat& B) {
  return {
    A.a * B.a + A.c * B.b,
    A.b * B.a + A.d * B.b,
    A.a * B.c + A.c * B.d,
    A.b * B.c + A.d * B.d,
    A.a * B.tx + A.c * B.ty + A.tx,
    A.b * B.tx + A.d * B.ty + A.ty
  };
}
inline Mat matTRS(float px, float py, float dx, float dy, float rotDeg, float sx, float sy) {
  const float rad = rotDeg * 0.0174532925f, cs = std::cos(rad), sn = std::sin(rad);
  const float a = cs * sx, b = sn * sx, c = -sn * sy, d = cs * sy;
  return {a, b, c, d, (px + dx) - (a * px + c * py), (py + dy) - (b * px + d * py)};
}

inline void decodeRle(const uint8_t* runs, uint32_t size, uint8_t* dst, int n) {
  int i = 0;
  for (uint32_t k = 0; k + 1 < size && i < n; k += 2) {
    const int run = runs[k];
    const uint8_t idx = runs[k + 1];
    const int end = (i + run < n) ? (i + run) : n;
    for (int j = i; j < end; ++j) dst[j] = idx;
    i = end;
  }
  for (; i < n; ++i) dst[i] = 0;
}

inline void blitSprite(uint16_t* px, Mood mood, bool blink, const Mat& M, int clipW) {
  const int mIdx = int(mood);
  const anime_assets::Sprite& sp = anime_assets::kSprites[mIdx];
  const anime_assets::BlinkPatch& bp = anime_assets::kBlinks[mIdx];
  static uint8_t sIdx[152 * 170];
  static int sCached = -1;
  static uint8_t bIdx[64 * 32];
  static int bCached = -1;

  if (sCached != mIdx) {
    decodeRle(sp.runs, sp.size, sIdx, int(sp.w) * int(sp.h));
    sCached = mIdx;
  }
  const bool useBlink = blink && bp.runs != nullptr && bp.w <= 64 && bp.h <= 32;
  if (useBlink && bCached != mIdx) {
    decodeRle(bp.runs, bp.size, bIdx, int(bp.w) * int(bp.h));
    bCached = mIdx;
  }

  const bool isIdentity = std::fabs(M.a - 1.0f) < 1e-4f && std::fabs(M.b) < 1e-4f
    && std::fabs(M.c) < 1e-4f && std::fabs(M.d - 1.0f) < 1e-4f
    && std::fabs(M.tx) < 0.05f && std::fabs(M.ty) < 0.05f;
  const int sw = int(sp.w), sh = int(sp.h);

  if (isIdentity) {
    for (int y = 0; y < sh && y < kH; ++y) {
      uint16_t* row = px + y * kW;
      const uint8_t* srcRow = sIdx + y * sw;
      for (int x = 0; x < sw && x < clipW && x < kW; ++x) {
        const uint8_t idx = srcRow[x];
        if (idx) row[x] = sp.palette[idx];
      }
      if (useBlink && y >= int(bp.y) && y < int(bp.y + bp.h)) {
        const uint8_t* brow = bIdx + (y - int(bp.y)) * int(bp.w);
        const int xEnd = (int(bp.x + bp.w) < clipW && int(bp.x + bp.w) < kW) ? int(bp.x + bp.w) : (clipW < kW ? clipW : kW);
        for (int x = int(bp.x); x < xEnd; ++x) {
          const uint8_t bidx = brow[x - int(bp.x)];
          if (bidx) row[x] = bp.palette[bidx];
        }
      }
    }
    return;
  }

  const float det = M.a * M.d - M.b * M.c;
  if (std::fabs(det) < 1e-5f) return;
  const float invDet = 1.0f / det;
  const float ia =  M.d * invDet, ic = -M.c * invDet;
  const float ib = -M.b * invDet, id =  M.a * invDet;
  const int32_t du_dx = int32_t(ia * 65536.0f), dv_dx = int32_t(ib * 65536.0f);
  const int32_t du_dy = int32_t(ic * 65536.0f), dv_dy = int32_t(id * 65536.0f);
  int32_t rowU = int32_t((ia * (0.5f - M.tx) + ic * (0.5f - M.ty)) * 65536.0f);
  int32_t rowV = int32_t((ib * (0.5f - M.tx) + id * (0.5f - M.ty)) * 65536.0f);
  const int bx0 = int(bp.x), by0 = int(bp.y), bx1 = bx0 + int(bp.w), by1 = by0 + int(bp.h), bw = int(bp.w);
  const int maxX = clipW < kW ? clipW : kW;

  for (int y = 0; y < kH; ++y) {
    uint16_t* row = px + y * kW;
    int32_t u = rowU, v = rowV;
    for (int x = 0; x < maxX; ++x) {
      const int sxp = u >> 16, syp = v >> 16;
      if (uint32_t(sxp) < uint32_t(sw) && uint32_t(syp) < uint32_t(sh)) {
        uint16_t col = 0;
        bool has = false;
        if (useBlink && sxp >= bx0 && sxp < bx1 && syp >= by0 && syp < by1) {
          const uint8_t bidx = bIdx[(syp - by0) * bw + (sxp - bx0)];
          if (bidx) { col = bp.palette[bidx]; has = true; }
        }
        if (!has) {
          const uint8_t idx = sIdx[syp * sw + sxp];
          if (idx) { col = sp.palette[idx]; has = true; }
        }
        if (has) row[x] = col;
      }
      u += du_dx; v += dv_dx;
    }
    rowU += du_dy; rowV += dv_dy;
  }
}

inline void sprite(uint16_t* px, const Frame& f) {
  // 1. Animation matrix (pivot + dx/dy + rot + sx/sy)
  float dx = 0.0f, dy = 0.0f, rot = 0.0f, sx = 1.0f, sy = 1.0f, pvx = 62.0f, pvy = 170.0f;
  const float nowT = float(f.now % 100000) / 1000.0f;
  if (f.bootPhase == 3) {
    // Boot phase 3: slide cleanly up from below into her resting slot with a soft bounce settle
    const float u = f.bootU < 0.0f ? 0.0f : (f.bootU > 1.0f ? 1.0f : f.bootU);
    const float c1 = 1.15f, c3 = c1 + 1.0f, pm = u - 1.0f;
    const float e = 1.0f + c3 * pm * pm * pm + c1 * pm * pm;
    dy += 170.0f * (1.0f - e);
  } else if (f.animKind != AnimNone) {
    const float u = f.animU;
    const float inv = 1.0f - u;
    const float easeOut = 1.0f - inv * inv * inv;
    if (f.animKind == AnimPaperSpin) {
      pvx = 62.0f; pvy = 85.0f;
      float c = std::cos(2.0f * 2.0f * 3.14159265f * easeOut);
      if (std::fabs(c) < 0.03f) c = c < 0.0f ? -0.03f : 0.03f;
      sx = c;
      dy = -std::fabs(std::sin(u * 3.14159265f * 2.0f)) * 4.0f;
    } else if (f.animKind == AnimShake) {
      pvx = 62.0f; pvy = 170.0f;
      dx = std::sin(u * 48.0f) * inv * 7.0f;
      dy = std::cos(u * 38.0f) * inv * 2.5f;
      rot = std::sin(u * 42.0f) * inv * 4.0f;
    } else if (f.animKind == AnimHop) {
      pvx = 62.0f; pvy = 170.0f;
      const float bounce = std::fabs(std::sin(u * 3.14159265f * 2.0f)) * (1.0f - 0.35f * u);
      sy = 1.0f + 0.07f * bounce - 0.04f * (1.0f - bounce) * inv;
      sx = 1.0f / std::sqrt(sy);
    } else if (f.animKind == AnimPop) {
      pvx = 62.0f; pvy = 95.0f;
      const float sc = 1.0f + 0.09f * std::sin(u * 3.14159265f);
      sx = sc; sy = sc;
    } else if (f.animKind == AnimTilt) {
      pvx = 62.0f; pvy = 170.0f;
      rot = std::sin(u * 3.14159265f * 2.0f) * inv * 5.0f;
    }
  } else {
    if (f.mood == Mood::Normal || f.mood == Mood::Cold || f.mood == Mood::Sleepy || f.mood == Mood::Happy || f.mood == Mood::Welcome) {
      sy *= 1.0f + 0.012f * std::sin(nowT * 2.2f);
    }
    if (f.live && std::isfinite(f.rpm) && f.rpm >= 5000.0 && f.gear != ' ' && f.gear != '-') {
      const float k = std::fmin(1.0f, float((f.rpm - 5000.0) / 2200.0));
      const float a = k * k;
      dx += std::sin(nowT * 36.0f) * 0.9f * a;
      dy += std::cos(nowT * 29.0f) * 0.5f * a;
    }
    if (f.downClutch) rot += std::sin(nowT * 14.0f) * 2.2f;
    if (f.mood == Mood::Ouch) dy += 3.0f;
  }
  const Mat M_anim = matTRS(pvx, pvy, dx, dy, rot, sx, sy);

  // 2. G-force matrix (zoom around (62, 168), cornering rotation around low pivot (62, 235))
  Mat M = M_anim;
  if (f.bootPhase != 3 && std::hypot(f.latG, f.longG) >= 0.005f) {
    const float lat = std::fmax(-1.2f, std::fmin(1.2f, f.latG));
    const float lon = std::fmax(-1.2f, std::fmin(1.2f, f.longG));
    const float gScale = std::fmax(0.76f, std::fmin(1.26f, 1.0f + lon * 0.22f));
    const Mat M_zoom = matTRS(62.0f, 168.0f, 0.0f, 0.0f, 0.0f, gScale, gScale);
    const Mat M_turn = matTRS(62.0f, 235.0f, lat * 4.0f, -lon * 4.5f, lat * 15.0f, 1.0f, 1.0f);
    M = matMul(matMul(M_turn, M_zoom), M_anim);
  }
  blitSprite(px, f.mood, f.blink, M, 176);
}

inline int inset(int row, int h, int r) {
  const int k = row < r ? r - 1 - row : (row >= h - r ? row - (h - r) : -1);
  if (k < 0) return 0;
  const float dy = float(k) + 0.5f, rr = float(r);
  return int(rr - std::sqrt(std::fmax(0.0f, rr * rr - dy * dy)) + 0.5f);
}
inline void roundRect(uint16_t* px, int x, int y, int w, int h, int r, uint16_t c, unsigned a = 255u) {
  for (int row = 0; row < h; ++row) { const int k = inset(row, h, r); fillAlpha(px, x + k, y + row, w - 2 * k, 1, c, a); }
}
inline void roundFrame(uint16_t* px, int x, int y, int w, int h, int r, uint16_t c) {
  int prev = inset(0, h, r);
  fill(px, x + prev, y, w - 2 * prev, 1, c);
  fill(px, x + inset(h - 1, h, r), y + h - 1, w - 2 * inset(h - 1, h, r), 1, c);
  for (int row = 0; row < h; ++row) {
    const int k = inset(row, h, r), lo = k < prev ? k : prev, hi = k < prev ? prev : k;
    fill(px, x + lo, y + row, hi - lo + 1, 1, c);
    fill(px, x + w - 1 - hi, y + row, hi - lo + 1, 1, c);
    prev = k;
  }
}
inline void quad(uint16_t* px, float x0, float y0, float x1, float y1, float w, uint16_t c) {
  const float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
  if (len <= 0.0f) return;
  const float nx = -dy / len * w * 0.5f, ny = dx / len * w * 0.5f;
  const Pt q[4] = {{x0 + nx, y0 + ny}, {x1 + nx, y1 + ny}, {x1 - nx, y1 - ny}, {x0 - nx, y0 - ny}};
  fillConvex(px, q, 4, c);
  disc(px, x1, y1, w * 0.5f, c);
}
inline void curve(uint16_t* px, Pt a, Pt b, Pt c, float w, uint16_t col) {
  Pt p = a;
  disc(px, a.x, a.y, w * 0.5f, col);
  for (int i = 1; i <= 8; ++i) {
    const float t = float(i) / 8.0f, u = 1.0f - t;
    const Pt q = {u * u * a.x + 2 * u * t * b.x + t * t * c.x, u * u * a.y + 2 * u * t * b.y + t * t * c.y};
    quad(px, p.x, p.y, q.x, q.y, w, col);
    p = q;
  }
}
inline void drop(uint16_t* px, float x, float y, float k) {
  // teardrop: a disc with a triangle on top, outlined
  for (int pass = 0; pass < 2; ++pass) {
    const float g = pass ? 0.0f : 1.6f * k;
    const uint16_t c = pass ? kSweat : kSweatLine;
    disc(px, x, y + 19.0f * k, 9.0f * k + g, c);
    const Pt t[3] = {{x, y - g * 1.4f}, {x - 8.6f * k - g, y + 17.0f * k}, {x + 8.6f * k + g, y + 17.0f * k}};
    fillConvex(px, t, 3, c);
  }
  quad(px, x - 5.0f * k, y + 17.0f * k, x - 3.0f * k, y + 23.0f * k, 2.0f * k, kInk);
}
inline void sparkle(uint16_t* px, float x, float y, float r) {
  const Pt v[4] = {{x, y - r}, {x + r * 0.28f, y}, {x, y + r}, {x - r * 0.28f, y}};
  const Pt h[4] = {{x - r, y}, {x, y - r * 0.28f}, {x + r, y}, {x, y + r * 0.28f}};
  fillConvex(px, v, 4, kAccent);
  fillConvex(px, h, 4, kAccent);
}
inline void vein(uint16_t* px, float cx, float cy, float r) {
  for (int pass = 0; pass < 2; ++pass)
    for (int i = 0; i < 4; ++i) {
      const float ang = float(i) * 1.5707963f, c = std::cos(ang), s = std::sin(ang);
      auto P = [&](float u, float v) { return Pt{cx + u * c - v * s, cy + u * s + v * c}; };
      curve(px, P(1.15f * r, -0.55f * r), P(0.05f * r, 0.0f), P(1.15f * r, 0.55f * r), pass ? 4.2f : 7.5f, pass ? kAnger : kInk);
    }
}
inline void hazard(uint16_t* px, int x, int y, int w, int h) {
  for (int yy = y; yy < y + h; ++yy)
    for (int xx = x; xx < x + w; ++xx) put(px, xx, yy, (((xx + yy) / 3) & 1) ? kBlack : kAccent);
}
inline void tri(uint16_t* px, float x, float y, float s, bool down, uint16_t c) {
  const Pt d[3] = {{x - s, y - s}, {x + s, y - s}, {x, y + s}};
  const Pt u[3] = {{x - s, y + s}, {x + s, y + s}, {x, y - s}};
  fillConvex(px, down ? d : u, 3, c);
}
inline void number(char* buf, int cap, double v, bool ok) {
  if (ok && std::isfinite(v)) std::snprintf(buf, size_t(cap), "%ld", long(std::lround(v)));
  else std::snprintf(buf, size_t(cap), "--");
}
}  // namespace draw_detail

// Her line, wrapped to two lines of at most 16 characters.
inline void sayLines(const char* say, char (&a)[24], char (&b)[24]) {
  a[0] = b[0] = 0;
  if (!say) return;
  const int n = int(std::strlen(say));
  if (n <= 16) { std::snprintf(a, sizeof(a), "%s", say); return; }
  int cut = 16;
  while (cut > 0 && say[cut] != ' ') --cut;
  if (cut <= 0) cut = 16;
  std::snprintf(a, sizeof(a), "%.*s", cut, say);
  std::snprintf(b, sizeof(b), "%s", say + cut + (say[cut] == ' ' ? 1 : 0));
}

inline void draw(uint16_t* px, const Frame& f) {
  using namespace draw_detail;
  using namespace anime_assets;
  if (!px) return;
  fill(px, 0, 0, kW, kH, kBg);

  // Boot splash phase 1: clean blank screen
  if (f.bootPhase == 1) return;

  // Boot splash phase 2: Alcy2 jumps out toward center at a random angle, says "Hi~!", then backs out
  if (f.bootPhase == 2) {
    const float u = f.bootU < 0.0f ? 0.0f : (f.bootU > 1.0f ? 1.0f : f.bootU);
    const float phi = f.bootAngleDeg * 0.0174532925f;
    const float ux = std::cos(phi), uy = std::sin(phi);
    const float ex = std::fabs(ux) > 1e-4f ? 160.0f / std::fabs(ux) : 999.0f;
    const float ey = std::fabs(uy) > 1e-4f ? 85.0f / std::fabs(uy) : 999.0f;
    const float rEdge = ex < ey ? ex : ey;
    const float rIn = rEdge - 56.0f, rOff = rEdge + 105.0f;
    const float c1 = 1.70158f, c3 = c1 + 1.0f;
    float r = rOff, wiggle = 0.0f;
    if (u < 0.22f) {
      const float p = u / 0.22f, pm = p - 1.0f;
      const float e = 1.0f + c3 * pm * pm * pm + c1 * pm * pm;
      r = rOff + (rIn - rOff) * e;
    } else if (u < 0.78f) {
      const float h = (u - 0.22f) / 0.56f;
      r = rIn - 4.0f * std::sin(h * 3.14159265f * 3.0f);
      wiggle = 4.0f * std::sin(h * 3.14159265f * 4.0f);
    } else {
      const float p = (u - 0.78f) / 0.22f;
      const float e = c3 * p * p * p - c1 * p * p;
      r = rIn + (rOff - rIn) * e;
    }
    const float cx = 160.0f + ux * r, cy = 85.0f + uy * r;
    const Mat M = matTRS(62.0f, 85.0f, cx - 62.0f, cy - 85.0f, f.bootAngleDeg - 90.0f + wiggle, 1.0f, 1.0f);
    blitSprite(px, Mood::Welcome, false, M, kW);

    if (u >= 0.16f && u <= 0.82f) {
      float bx = 160.0f - ux * 88.0f;
      float by = 85.0f - uy * 36.0f;
      if (bx < 48.0f) bx = 48.0f; else if (bx > 272.0f) bx = 272.0f;
      if (by < 30.0f) by = 30.0f; else if (by > 140.0f) by = 140.0f;
      const int rx = int(bx) - 36, ry = int(by) - 18;
      roundRect(px, rx, ry, 72, 36, 7, kPanel, 242u);
      roundFrame(px, rx, ry, 72, 36, 7, kAccent);
      text(px, int(bx), int(by) + 7, fSay, "Hi~!", kInk, 1);
      const float spk = 1.0f + 0.25f * std::sin(u * 28.0f);
      sparkle(px, bx - 40.0f, by - 14.0f, 7.0f * spk);
      sparkle(px, bx + 40.0f, by + 12.0f, 6.0f / spk);
    }
    return;
  }

  // 1. Her (152 px wide sprite + per-pose blink patch, animated + G-force swayed)
  sprite(px, f);

  // 2. Soft horizontal blue gloom fade on MISS shift results only (covers all 152 px of hair cleanly)
  if ((f.fx & FxGloom) && f.shiftResult) {
    fillAlpha(px, 0, 0, 118, kH, kGloom, 77u);
    for (int x = 118; x < 166; ++x) {
      const unsigned a = unsigned(77 * (166 - x) / 48);
      if (a) fillAlpha(px, x, 0, 1, kH, kGloom, a);
    }
  }

  // 3. Gauge on top of her hair: RPM lane (Alcy1 style)
  const int L0 = 104, L1 = 316, y0 = 10, y1 = 28;
  auto lx = [&](double r) { return float(L0) + float(std::fmax(0.0, std::fmin(8000.0, r)) / 8000.0) * float(L1 - L0); };
  const double lim = limitOf(f.oil);
  const bool hasRpm = std::isfinite(f.rpm);
  const int xLim = int(lx(lim)), xr = hasRpm ? int(lx(f.rpm)) : L0;
  for (int x = L0; x < L1; ++x) {
    const int seg = int(float(x - L0) / float(L1 - L0) * 8.0f);
    if (seg > 0 && x == int(lx(seg * 1000.0))) continue;   // 1 px cut between thousand segments
    for (int y = y0; y < y1; ++y) {
      uint16_t c = kPanel;
      if (f.live && x >= xLim && ((x + y) % 5) < 2) c = kHatch;
      if (hasRpm && x < xr && y >= y0 + 6) {
        const float k = float(x - L0) / float(xr > L0 ? xr - L0 : 1);
        c = lilygo_ui::detail::blend(kDivider, kSoft, unsigned(k * 255.0f));
      }
      put(px, x, y, c);
    }
  }
  for (int k = 1; k <= 7; ++k) { char d[2] = {char('0' + k), 0}; text(px, int(lx(k * 1000.0)) + 2, y0 + 7, fTiny, d, kLabel); }
  const int gear = f.gear >= '1' && f.gear <= '6' ? f.gear - '0' : 0;
  if (gear && std::isfinite(f.speed) && f.speed >= 5.0) {
    fillAlpha(px, int(lx(raijin::target(f.speed, gear))), y0, 1, y1 - y0, kInk, 180u);
    const int gs[2] = {gear - 1, gear + 1};
    for (int i = 0; i < 2; ++i) {
      const int g = gs[i];
      if (g < 1 || g > 6) continue;
      const double r = raijin::target(f.speed, g);
      if (!(r >= 600.0 && r <= 8000.0)) continue;
      const bool down = i == 0;
      const uint16_t col = r > lim ? kHot : (down ? kAccent : kSoft);
      const float x = lx(r);
      fill(px, int(x) - 2, y0 + 1, 5, y1 - y0 - 2, col);
      tri(px, x, 5.0f, 4.0f, down, col);
      char d[2] = {char('0' + g), 0};
      text(px, int(x) + 6, 9, fLabel, d, col);
    }
  }
  if (hasRpm) {
    fillAlpha(px, xr - 3, y0 - 2, 7, y1 - y0 + 4, kInk, 64u);
    fill(px, xr - 1, y0 - 3, 3, y1 - y0 + 6, f.rpm >= lim ? kHot : kInk);
  }

  // Clutch, brake, throttle: plain lines at the right edge, told apart by colour.
  const double pv[3] = {f.clutch, f.brake, f.throttle};
  const uint16_t pc[3] = {kAccent, kHot, kGood};
  for (int i = 0; i < 3; ++i) {
    const int x = 305 + i * 5, top = 34, bot = 126, h = bot - top;
    fill(px, x, top, 3, h, kPanel);
    if (std::isfinite(pv[i]) && pv[i] > 0.01) { const int fh = int(std::fmin(1.0, pv[i]) * h + 0.5); fill(px, x, bot - fh, 3, fh, pc[i]); }
  }

  // Gear, as big as the space allows. Amber near the limit, red past it, dim while the clutch holds it.
  char gb[2] = {f.live ? f.gear : '-', 0};
  if (gb[0] != ' ') {
    uint16_t gc = kInk;
    if (!f.live || f.gearDim) gc = kLabel;
    else if (gb[0] == 'R') gc = kSweat;
    else if (hasRpm && f.rpm >= lim) gc = kHot;
    else if (hasRpm && f.rpm >= lim - 1100.0) gc = kAmber;
    text(px, 178, 126, fGear, gb, gc, 1);
  }

  // Right column: RPM big on top, speed and fuel side by side under it.
  char buf[12];
  text(px, 300, 44, fLabel, "RPM", kLabel, 2);
  number(buf, sizeof(buf), hasRpm ? std::round(f.rpm / 10.0) * 10.0 : NAN, hasRpm);
  text(px, 300, 76, fBig, buf, !hasRpm ? kLabel : (f.rpm >= lim ? kHot : kInk), 2);
  text(px, 258, 96, fLabel, "KM/H", kLabel, 2);
  number(buf, sizeof(buf), f.speed, true);
  text(px, 258, 124, fMid, buf, std::isfinite(f.speed) ? kInk : kLabel, 2);
  const bool sloshPhase = f.fuelSlosh && ((f.now / 125) % 2 == 0);
  const uint16_t fuelLabelCol = sloshPhase ? kAccent : kLabel;
  uint16_t fuelValCol = kLabel;
  if (std::isfinite(f.fuel)) {
    if (f.fuel < 8.0) fuelValCol = sloshPhase ? kAccent : kHot;
    else fuelValCol = sloshPhase ? kAccent : kInk;
  }
  text(px, 300, 96, fLabel, "FUEL L", fuelLabelCol, 2);
  number(buf, sizeof(buf), f.fuel, true);
  text(px, 300, 124, fMid, buf, fuelValCol, 2);

  // Tiles: oil, water, intake air. A warning fills the whole tile: blue below 80, yellow above 110, red above 120.
  auto tile = [&](int x, const char* name, double v, bool temp) {
    const bool has = std::isfinite(v);
    uint16_t bg = kPanel;
    if (temp && has) bg = v < 80.0 ? kCold : (v > 120.0 ? kHot : (v > 110.0 ? kAccent : kPanel));
    const bool flood = bg != kPanel;
    roundRect(px, x, 129, 61, 40, 4, bg);
    text(px, x + 4, 139, fLabel, name, flood ? (bg == kAccent ? kBlack : kInk) : kLabel);
    char b2[8];
    number(b2, sizeof(b2), v, true);
    text(px, x + 59, 167, fBig, b2, flood ? (bg == kAccent ? kBlack : kInk) : (has ? kInk : kLabel), 2);
  };
  tile(128, "OIL", f.oil, true);
  tile(192, "WAT", f.cool, true);
  tile(256, "AIR", f.air, false);

  // 4. Foreground FX on top of the gauge (hidden while sliding in during boot phase 3)
  const float t = float(f.now % 100000) / 1000.0f;
  if (f.bootPhase != 3) {
    if (f.fx & FxSweat) { const float dy = std::fmod(t * 8.0f, 8.0f); drop(px, 15.0f, 12.0f + dy, 1.15f); drop(px, 27.0f, 50.0f + dy * 0.6f, 0.6f); }
    if (f.fx & FxQuestion) outlined(px, 114, 72, fMark, "?", kSweat, kLine, 1);
    if ((f.fx & FxBang) && (f.mood == Mood::Shift || f.revExcited)) outlined(px, 14, 46, fMark, "!", kAccent, kLine, 1);
    if (f.fx & FxAnger) vein(px, 19.0f, 26.0f, 15.0f * (1.0f + 0.08f * std::sin(t * 10.0f)));
    if (f.fx & FxSparkle) {
      const float k = 1.0f + 0.25f * std::sin(t * 8.0f);
      sparkle(px, 14, 22, 12 * k); sparkle(px, 110, 16, 10 / k); sparkle(px, 114, 64, 8 * k); sparkle(px, 9, 86, 7 / k);
    }
    if (f.fx & FxZzz) { const int o = int(std::fmod(t * 4.0f, 8.0f)); text(px, 6, 46 - o, fZSmall, "z", kZzz); text(px, 16, 30 - o, fZBig, "Z", kZzz); }
  }

  // 5. Dialogue box, the bottom third of her area: the shift card, or her line.
  if (f.bootPhase == 3 && f.bootU < 0.85f) return;
  if (f.card.on) {
    const uint16_t col = f.card.heelToe ? kAccent : rankColour(f.card.rank);
    roundRect(px, 3, 113, 118, 54, 5, kBg, 235u);
    roundFrame(px, 3, 113, 118, 54, 5, col);
    char a[4], b[4];
    std::snprintf(a, sizeof(a), "%d", f.card.from); std::snprintf(b, sizeof(b), "%d", f.card.to);
    int x = text(px, 9, 131, fCard, a, kInk);
    tri(px, float(x) + 5.0f, 124.0f, 4.0f, f.card.to < f.card.from, col);
    text(px, x + 11, 131, fCard, b, kInk);
    roundRect(px, 50, 117, 66, 17, 3, col);
    text(px, 83, 130, fBadge, f.card.heelToe ? "HEEL-TOE" : raijin::rankName(f.card.rank), kBlack, 1);
    char g[12];
    std::snprintf(g, sizeof(g), "%s%d", f.card.gap > 0 ? "+" : "", f.card.gap);
    text(px, 9, 160, fGap, g, col);
    text(px, 116, 160, fLabel, f.card.heelToe ? "heel-toe" : "rpm", kLabel, 2);
  } else if (f.say) {
    roundRect(px, 3, 113, 118, 54, 5, kBg, 235u);
    roundFrame(px, 3, 113, 118, 54, 5, f.sayColor);
    if (f.sayColor == kAccent) hazard(px, 5, 114, 114, 4);
    else fill(px, 5, 114, 114, 4, f.sayColor);
    char a[24], b[24];
    sayLines(f.say, a, b);
    if (b[0]) { text(px, 62, 140, fSay, a, kInk, 1); text(px, 62, 157, fSay, b, kInk, 1); }
    else text(px, 62, 149, fSay, a, kInk, 1);
  }
}

inline void drawToast(uint16_t* px, const char* msg) {
  if (!msg || !msg[0]) return;
  draw_detail::roundRect(px, 24, 64, 272, 40, 6, kBg, 240u);
  draw_detail::roundFrame(px, 24, 64, 272, 40, 6, kAccent);
  draw_detail::text(px, 160, 89, anime_assets::fSay, msg, kInk, 1);
}

// v0.5.25: EyeSight forward-obstacle BRAKE overlay, drawn over the center of any active gauge page.
inline void drawBrakeAlert(uint16_t* px) {
  using namespace draw_detail;
  using namespace anime_assets;
  if (!px) return;
  roundRect(px, 20, 30, 280, 110, 8, kHot, 250u);
  roundFrame(px, 20, 30, 280, 110, 8, kInk);
  roundFrame(px, 21, 31, 278, 108, 7, kInk);
  const char* msg = "BRAKE";
  const int scale = 4;
  const int totalW = width(fSay, msg) * scale;
  int x = 160 - totalW / 2;
  const int base = 104;
  for (int idx = 0; msg[idx]; ++idx) {
    const Glyph* g = find(fSay, msg[idx]);
    if (!g) continue;
    const uint8_t* d = fSay.data + g->offset;
    const int n = int(g->w) * int(g->h);
    int i = 0;
    while (i < n) {
      const uint8_t b = *d++;
      const unsigned a = b >> 4;
      const int run = (b & 15) + 1;
      if (a) {
        for (int k = 0; k < run && i + k < n; ++k) {
          const int gx = (i + k) % g->w;
          const int gy = (i + k) / g->w;
          fillAlpha(px, x + (g->x + gx) * scale, base + (g->y + gy) * scale, scale, scale, kInk, a * 17u);
        }
      }
      i += run;
    }
    x += g->adv * scale;
  }
}
}  // namespace anime
