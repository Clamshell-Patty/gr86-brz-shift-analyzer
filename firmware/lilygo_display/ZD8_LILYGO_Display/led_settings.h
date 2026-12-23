#pragma once
// Shift light LED settings: what each LED does, the shift light steps and colours,
// the RPM points, brightness and four presets. Pure code: the LILYGO sketch stores the text form in NVS
// and sends the frames over SPI.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "shift_light.h"

namespace ledcfg {
using shiftlight::Rgb;

constexpr unsigned kMax = 20;       // LEDs a setting can describe (up to a 20-LED strip)
constexpr unsigned kBands = 8;      // colour bands in lighting order
constexpr unsigned kSlots = 4;      // presets kept on the board
constexpr unsigned kNameMax = 16;
constexpr size_t kTextMax = 1024;   // longest text form, with room to spare
constexpr uint8_t kTurnSync = 255;  // turnHz10 sentinel: follow live 0x390 B6 car blink

enum class Fn : uint8_t { Off, Shift, Abs, Vsc, TurnL, TurnR, BsmL, BsmR, Brake, Dist, LdwL, LdwR };
enum class Dir : uint8_t { Ltr, Rtl, Out, In };
enum class Curve : uint8_t { Linear, Square, Cube };
enum class Kind : uint8_t { None, Rgb, Rainbow };
enum class Style : uint8_t { Prog, Fill4k };

struct Colour {
  Kind kind = Kind::None;
  Rgb rgb{};
  static Colour hex(uint32_t v) { Colour c; c.kind = Kind::Rgb; c.rgb = Rgb{uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)}; return c; }
  static Colour rainbow() { Colour c; c.kind = Kind::Rainbow; return c; }
  bool operator==(const Colour& o) const {
    return kind == o.kind && (kind != Kind::Rgb || (rgb.r == o.rgb.r && rgb.g == o.rgb.g && rgb.b == o.rgb.b));
  }
};
struct Band { uint8_t n = 1; Colour c; };
template <size_t N> inline void setText(char (&dst)[N], const char* src) {
  size_t i = 0;
  for (; src[i] && i + 1 < N; ++i) dst[i] = src[i];
  dst[i] = 0;
}

struct Settings {
  char name[kNameMax + 1] = "Default";
  uint8_t count = 20;
  Fn fn[kMax]{};
  Colour own[kMax]{};                 // a colour set on one LED; None uses its function's colour
  Colour turn, abs, vsc;              // function colours
  uint8_t turnHz10 = 15, absHz10 = 30, vscHz10 = 30;      // flash while active; kTurnSync = car sync
  Colour brake = Colour::hex(0xFF0000); uint8_t brakeHz10 = 60;
  Colour ldw = Colour::hex(0x00FFFF); uint8_t ldwHz10 = 30;
  Colour bsmAdj = Colour::hex(0xFFFF00); uint8_t bsmAdjHz10 = 0;
  Colour bsmApp = Colour::hex(0xFF0000); uint8_t bsmAppHz10 = 0;
  Colour bsmTurn = Colour::hex(0xFF0000); uint8_t bsmTurnHz10 = 60;
  Dir dir = Dir::Out;
  uint8_t group = 2;                  // LEDs per step: 1-4 one way, 2/4/6 for outside in and inside out
  uint8_t bandCount = 0;
  Band bands[kBands]{};
  Colour flashA, flashB;              // alternate at the shift point; flashB may be None
  uint8_t flashHz = 8;                // 0 = steady flashA
  uint16_t flashRpm = 6800, stepRpm = 350;     // warm: flash RPM, each step one interval below the last
  bool oilGate = true;                // below oilTarget (or with no oil reading) use the cold points
  int16_t oilTarget = 80;
  uint16_t coldFlashRpm = 4500, coldStepRpm = 150;
  uint8_t ratio = 25;                 // LED brightness at full knob, percent of full colour
  Curve curve = Curve::Square;
  Style style = Style::Prog;          // v0.5.25: Prog (bands) or Fill4k (fill 1-by-1 to fillEndRpm then full-bar colour climb)
  uint16_t fillEndRpm = 4000;
  bool adaptive = false;              // v0.5.26: per-LED gear-ratio downshift G/Y/R map in gears 2..6
  uint16_t downWarnRpm = 5500, downLimitRpm = 6500;
  bool firstGearLead = true;          // v0.5.26: 1st-gear-only predictive dRPM/dt flash lead
  Dir distDir = Dir::Out;
  uint8_t distGroup = 2;
  uint8_t distBandCount = 3;
  Band distBands[kBands] = {{6, Colour::hex(0x00FF00)}, {4, Colour::hex(0xFFFF00)}, {4, Colour::hex(0xFF0000)}};
  Colour distFlashA = Colour::hex(0xFF0000), distFlashB{};
  uint8_t distFlashHz = 8;
  uint8_t distStart = 14, distFlash = 2;
  bool distBrakeFlash = true;
  bool bootAnim = true;               // power-on startup animation (shift light + Alcy2 boot splash)
};

// 20 LEDs: BSM L, ABS, 16 shift, TC/VSC, BSM R. Fewer than 8: all shift.
inline void standardLayout(Settings& s, unsigned n) {
  s.count = uint8_t(n < 1 ? 1 : n > kMax ? kMax : n);
  for (unsigned i = 0; i < kMax; ++i) { s.fn[i] = Fn::Off; s.own[i] = Colour{}; }
  for (unsigned i = 0; i < s.count; ++i) s.fn[i] = Fn::Shift;
  if (s.count >= 8) {
    const unsigned n1 = s.count - 1;
    s.fn[0] = Fn::BsmL; s.fn[1] = Fn::Abs;
    s.fn[n1 - 1] = Fn::Vsc; s.fn[n1] = Fn::BsmR;
  }
}
inline Settings defaults() {
  Settings s;
  standardLayout(s, 20);
  s.turn = Colour::hex(0x00FF00); s.abs = Colour::hex(0x0000FF); s.vsc = Colour::hex(0xFF8000);
  s.bandCount = 3;
  s.bands[0] = {6, Colour::hex(0x00FF00)}; s.bands[1] = {6, Colour::hex(0xFFFF00)}; s.bands[2] = {4, Colour::hex(0xFF0000)};
  s.flashA = Colour::hex(0xFF00FF); s.flashB = Colour::hex(0xFFFFFF);
  s.adaptive = true;
  return s;
}
inline Settings trackPreset() {
  Settings s = defaults();
  setText(s.name, "Track");
  s.fn[0] = Fn::BsmL; s.fn[1] = Fn::Abs;
  for (unsigned i = 2; i < 18; ++i) s.fn[i] = Fn::Shift;
  s.fn[18] = Fn::Abs; s.fn[19] = Fn::BsmR;
  s.dir = Dir::Out; s.group = 2; s.adaptive = false;
  s.flashRpm = 6800; s.stepRpm = 300;
  s.bandCount = 3;
  s.bands[0] = {6, Colour::hex(0x00FF00)}; s.bands[1] = {6, Colour::hex(0xFFFF00)}; s.bands[2] = {4, Colour::hex(0xFF0000)};
  return s;
}
inline Settings safetyPreset() {
  Settings s = defaults();
  setText(s.name, "Safety");
  s.fn[0] = Fn::TurnL; s.fn[1] = Fn::BsmL; s.fn[2] = Fn::Abs;
  for (unsigned i = 3; i < 17; ++i) s.fn[i] = Fn::Dist;
  s.fn[17] = Fn::Vsc; s.fn[18] = Fn::BsmR; s.fn[19] = Fn::TurnR;
  return s;
}
inline Settings adaptivePreset() {
  Settings s = defaults();
  setText(s.name, "Adaptive");
  for (unsigned i = 0; i < 20; ++i) s.fn[i] = Fn::Shift;
  s.dir = Dir::Ltr; s.group = 1; s.style = Style::Prog;
  s.flashRpm = 6800; s.stepRpm = 250;
  s.adaptive = true; s.downWarnRpm = 5500; s.downLimitRpm = 6500;
  s.bandCount = 3;
  s.bands[0] = {8, Colour::hex(0x00FF00)}; s.bands[1] = {6, Colour::hex(0xFFFF00)}; s.bands[2] = {6, Colour::hex(0xFF0000)};
  return s;
}

// ---------- the shift light & distance bar model ----------
// LED indices in the order they light, grouped into steps. Returns the step count; order[] gets the LEDs,
// stepEnd[k] is one past the last entry of step k.
struct Steps { uint8_t order[kMax]; uint8_t stepEnd[kMax]; unsigned count = 0, leds = 0; };
inline Steps stepsFor(const Settings& c, Fn target, Dir dir, uint8_t group) {
  Steps r;
  uint8_t s[kMax]; unsigned n = 0;
  for (unsigned i = 0; i < c.count; ++i) if (c.fn[i] == target) s[n++] = uint8_t(i);
  const unsigned g = group ? group : 1;
  if (dir == Dir::Ltr || dir == Dir::Rtl) {
    for (unsigned i = 0; i < n; ++i) r.order[i] = dir == Dir::Ltr ? s[i] : s[n - 1 - i];
    for (unsigned i = 0; i < n; i += g) r.stepEnd[r.count++] = uint8_t(i + g < n ? i + g : n);
  } else {
    // pairs from the outside in; "In" lights them from the middle out
    uint8_t pa[kMax], pb[kMax]; bool single[kMax]; unsigned pairs = 0;
    for (int a = 0, b = int(n) - 1; a <= b; ++a, --b) { pa[pairs] = s[a]; pb[pairs] = s[b]; single[pairs] = a == b; ++pairs; }
    const unsigned per = g / 2 ? g / 2 : 1;
    unsigned k = 0;
    for (unsigned p = 0; p < pairs; ++p) {
      const unsigned q = dir == Dir::Out ? p : pairs - 1 - p;
      r.order[k++] = pa[q];
      if (!single[q]) r.order[k++] = pb[q];
      if ((p + 1) % per == 0 || p + 1 == pairs) r.stepEnd[r.count++] = uint8_t(k);
    }
  }
  r.leds = n;
  return r;
}
inline Steps steps(const Settings& c) { return stepsFor(c, Fn::Shift, c.dir, c.group); }
inline Steps distSteps(const Settings& c) { return stepsFor(c, Fn::Dist, c.distDir, c.distGroup); }
// The RPM where step k lights: progressive counts down from flash, Fill4k fills 1500..fillEndRpm.
inline int32_t fillEndAt(const Settings& c, bool cold) {
  const int32_t flash = cold ? c.coldFlashRpm : c.flashRpm;
  int32_t end = int32_t(c.fillEndRpm);
  if (end > flash - 200) end = flash - 200;
  if (end < 1500) end = 1500;
  return end;
}
inline int32_t stepRpm(const Settings& c, bool cold, unsigned k, unsigned stepCount) {
  const int32_t flash = cold ? c.coldFlashRpm : c.flashRpm, step = cold ? c.coldStepRpm : c.stepRpm;
  if (c.style == Style::Fill4k) {
    const int32_t end = fillEndAt(c, cold);
    const int32_t start = end < 1500 ? end : 1500;
    if (stepCount <= 1) return end;
    return start + int32_t((int64_t(end - start) * int64_t(k)) / int64_t(stepCount - 1));
  }
  return flash - int32_t(stepCount - k) * step;
}
// Cold points while the oil is below the target; with no oil reading, cold (the lower, safer limit).
inline bool cold(const Settings& c, float oilC) { return c.oilGate && !(oilC >= c.oilTarget); }

// Rainbow: hue moves with time and along the strip (prototype hex(), HSL at full saturation).
inline Rgb hue(float h) {
  auto f = [h](float n) {
    float k = std::fmod(n + h / 30.f, 12.f);
    float m = std::fmin(std::fmin(k - 3.f, 9.f - k), 1.f);
    const float v = .5f - .5f * std::fmax(-1.f, m);
    return uint8_t(std::floor(255.f * v + .5f));
  };
  return Rgb{f(0), f(8), f(4)};
}
inline bool resolve(const Colour& c, unsigned i, unsigned n, uint32_t t, Rgb& out) {
  if (c.kind == Kind::None) return false;
  if (c.kind == Kind::Rgb) { out = c.rgb; return true; }
  out = hue(std::fmod(float(t) * .15f + float(i) * 360.f / float(n ? n : 1), 360.f));
  return true;
}

struct Inputs {
  float rpm = NAN, oilC = NAN;   // NAN when there is no fresh reading
  bool turnL = false, turnR = false, abs = false, vsc = false;
  bool turnLiveValid = false, turnLLamp = false, turnRLamp = false;
  bool bsmLAdj = false, bsmLApp = false, bsmRAdj = false, bsmRApp = false;
  bool brake = false, ldwL = false, ldwR = false;
  uint8_t dist = 0;              // 1..14 close..far, 15 clear, 0 none
  uint8_t gear = 0;              // 1..6 when known; 0 otherwise (neutral/clutch/unknown)
  float downRpm = NAN;           // predicted RPM in gear - 1 for gears 2..6
  float rpmRate = 0.f;           // live dRPM/dt (RPM/s) for 1st-gear adaptive flash
};
// Indicator functions: constant, or flashing at their own rate while active.
inline bool flashOn(uint8_t hz10, uint32_t t) { return !hz10 || (uint64_t(t) * hz10 / 5000) % 2 == 0; }
inline Colour bandSlot(const Settings& c, unsigned idx) {
  if (!c.bandCount) return idx == 0 ? Colour::hex(0x00FF00) : idx == 1 ? Colour::hex(0xFFFF00) : Colour::hex(0xFF0000);
  return c.bands[idx < c.bandCount ? idx : c.bandCount - 1].c;
}

// Fills px[0..kMax) at full colour for time t (ms); LEDs past count stay off. The caller scales it.
inline void render(const Settings& c, const Inputs& in, uint32_t t, Rgb* px) {
  static constexpr float kGearRatios[7] = {0.f, 3.626f, 2.189f, 1.541f, 1.213f, 1.000f, 0.767f};
  Colour col[kMax]{};
  const Steps st = steps(c);
  if (std::isfinite(in.rpm) && st.count) {
    const bool cd = cold(c, in.oilC);
    const int32_t flash = cd ? c.coldFlashRpm : c.flashRpm;
    int32_t effFlash = flash;
    if (c.firstGearLead && !cd && in.gear == 1 && in.rpmRate > 0.f) {
      const int32_t target = flash + 550;
      int32_t pred = target - int32_t(in.rpmRate * 0.55f);
      if (pred < flash - 1000) pred = flash - 1000;
      if (pred > flash) pred = flash;
      effFlash = pred;
    }
    const bool atFlash = in.rpm >= float(effFlash);
    unsigned lit = 0;
    for (unsigned k = 0; k < st.count; ++k) if (in.rpm >= float(stepRpm(c, cd, k, st.count))) ++lit;
    const bool phaseA = !c.flashHz || (uint64_t(t) * c.flashHz / 500) % 2 == 0;
    const bool perLedAdapt = !atFlash && c.adaptive && in.gear >= 2 && in.gear <= 6;
    const float ratioMul = perLedAdapt ? (kGearRatios[in.gear - 1] / kGearRatios[in.gear]) : 0.f;
    // Uniform override colour for Fill4k colour climb when not using per-LED adaptive downshift (never affects flash).
    bool useUniform = false;
    Colour uniformCol{};
    if (!atFlash && !perLedAdapt && c.style == Style::Fill4k) {
      useUniform = true;
      const int32_t end = fillEndAt(c, cd);
      if (in.rpm < float(end)) uniformCol = bandSlot(c, 0);
      else {
        const float span = float(flash > end ? flash - end : 1);
        const float frac = (in.rpm - float(end)) / span;
        uniformCol = frac < (1.f / 3.f) ? bandSlot(c, 0) : frac < (2.f / 3.f) ? bandSlot(c, 1) : bandSlot(c, 2);
      }
    }
    // band colour of each shift LED, counted in lighting order
    unsigned k = 0, step = 0;
    for (unsigned j = 0; j < st.leds; ++j) {
      while (step < st.count && j >= st.stepEnd[step]) ++step;
      const unsigned i = st.order[j];
      if (atFlash) col[i] = phaseA ? c.flashA : c.flashB;
      else if (step < lit) {
        Colour b = uniformCol;
        if (perLedAdapt) {
          const float stepDown = float(stepRpm(c, cd, step, st.count)) * ratioMul;
          b = stepDown < float(c.downWarnRpm) ? bandSlot(c, 0)
            : stepDown <= float(c.downLimitRpm) ? bandSlot(c, 1) : bandSlot(c, 2);
        } else if (!useUniform) {
          b = c.bandCount ? c.bands[c.bandCount - 1].c : Colour::hex(0xFFFFFF);
          unsigned acc = 0;
          for (unsigned q = 0; q < c.bandCount; ++q) { acc += c.bands[q].n; if (k < acc) { b = c.bands[q].c; break; } }
        }
        col[i] = c.own[i].kind != Kind::None ? c.own[i] : b;
      }
      ++k;
    }
  }
  const Steps ds = distSteps(c);
  if (ds.count) {
    const bool hasDist = in.dist >= 1 && in.dist <= c.distStart;
    const bool atDistFlash = (in.dist >= 1 && in.dist <= c.distFlash) || (c.distBrakeFlash && in.brake);
    unsigned lit = 0;
    if (!atDistFlash && hasDist) {
      const unsigned span = c.distStart > c.distFlash ? unsigned(c.distStart - c.distFlash) : 1u;
      const unsigned closeness = unsigned(c.distStart - in.dist) + 1u;
      lit = (closeness * ds.count + span - 1u) / span;
      if (lit > ds.count) lit = ds.count;
    }
    const bool dPhaseA = !c.distFlashHz || (uint64_t(t) * c.distFlashHz / 500) % 2 == 0;
    unsigned k = 0, step = 0;
    for (unsigned j = 0; j < ds.leds; ++j) {
      while (step < ds.count && j >= ds.stepEnd[step]) ++step;
      const unsigned i = ds.order[j];
      if (atDistFlash) col[i] = dPhaseA ? c.distFlashA : c.distFlashB;
      else if (step < lit) {
        Colour b = c.distBandCount ? c.distBands[c.distBandCount - 1].c : Colour::hex(0xFFFFFF);
        unsigned acc = 0;
        for (unsigned q = 0; q < c.distBandCount; ++q) { acc += c.distBands[q].n; if (k < acc) { b = c.distBands[q].c; break; } }
        col[i] = c.own[i].kind != Kind::None ? c.own[i] : b;
      }
      ++k;
    }
  }
  for (unsigned i = 0; i < c.count; ++i) {
    const Fn f = c.fn[i];
    if (f == Fn::TurnL || f == Fn::TurnR) {
      const bool isL = f == Fn::TurnL;
      bool lit = false;
      if (c.turnHz10 == kTurnSync) {
        lit = in.turnLiveValid ? (isL ? in.turnLLamp : in.turnRLamp) : ((isL ? in.turnL : in.turnR) && (t % 660) < 340);
      } else {
        lit = (isL ? in.turnL : in.turnR) && flashOn(c.turnHz10, t);
      }
      if (lit) col[i] = c.own[i].kind != Kind::None ? c.own[i] : c.turn;
    } else if (f == Fn::Abs && in.abs) {
      if (flashOn(c.absHz10, t)) col[i] = c.own[i].kind != Kind::None ? c.own[i] : c.abs;
    } else if (f == Fn::Vsc && in.vsc) {
      if (flashOn(c.vscHz10, t)) col[i] = c.own[i].kind != Kind::None ? c.own[i] : c.vsc;
    } else if (f == Fn::Brake && in.brake) {
      if (flashOn(c.brakeHz10, t)) col[i] = c.own[i].kind != Kind::None ? c.own[i] : c.brake;
    } else if ((f == Fn::LdwL && in.ldwL) || (f == Fn::LdwR && in.ldwR)) {
      if (flashOn(c.ldwHz10, t)) col[i] = c.own[i].kind != Kind::None ? c.own[i] : c.ldw;
    } else if (f == Fn::BsmL || f == Fn::BsmR) {
      const bool isL = f == Fn::BsmL;
      const bool adj = isL ? in.bsmLAdj : in.bsmRAdj;
      const bool app = isL ? in.bsmLApp : in.bsmRApp;
      const bool warn = isL ? (in.turnL || in.ldwL) : (in.turnR || in.ldwR);
      if (adj || app) {
        const Colour* bc = app ? &c.bsmApp : &c.bsmAdj;
        const uint8_t bhz = warn ? c.bsmTurnHz10 : app ? c.bsmAppHz10 : c.bsmAdjHz10;
        if (bc->kind != Kind::None && flashOn(bhz, t)) col[i] = c.own[i].kind != Kind::None ? c.own[i] : *bc;
      }
    }
  }
  for (unsigned i = 0; i < kMax; ++i) {
    px[i] = Rgb{};
    if (i < c.count) resolve(col[i], i, c.count, t, px[i]);
  }
}

// LED colour scale 0..ratio for knob position x, with the chosen curve.
inline float scale(const Settings& c, float x) {
  const float k = c.ratio / 100.f, v = shiftlight::clamp01(x);
  return c.curve == Curve::Linear ? k * v : c.curve == Curve::Square ? k * v * v : k * v * v * v;
}

// ---------- the function demo (prototype "Demo"): every function in turn, repeated ----------
enum class Part : uint8_t {
  TurnL, TurnR, BsmLAdj, BsmLApp, BsmLTurn, BsmRAdj, BsmRApp, BsmRTurn,
  Abs, Vsc, Brake, LdwL, LdwR, DistSweep, DistFlash, WarmSweep, WarmFlash, ColdSweep, ColdFlash, Walk
};
inline const char* partName(Part p) {
  static const char* names[] = {
    "turn L", "turn R", "bsm L adj", "bsm L app", "bsm L turn", "bsm R adj", "bsm R app", "bsm R turn",
    "abs", "vsc", "brake", "ldw L", "ldw R", "dist sweep", "dist flash", "warm sweep", "warm flash", "cold sweep", "cold flash", "walk"
  };
  return names[int(p)];
}
struct Show { Part parts[20]; uint16_t ms[20]; unsigned count = 0; uint32_t length = 0; };
inline Show showScript(const Settings& c) {
  Show s;
  bool has[12]{};
  for (unsigned i = 0; i < c.count; ++i) has[int(c.fn[i])] = true;
  auto add = [&s](Part p, uint16_t ms) { s.parts[s.count] = p; s.ms[s.count++] = ms; s.length += ms; };
  if (has[int(Fn::TurnL)]) add(Part::TurnL, 2200);
  if (has[int(Fn::TurnR)]) add(Part::TurnR, 2200);
  if (has[int(Fn::BsmL)]) { add(Part::BsmLAdj, 1200); add(Part::BsmLApp, 1400); add(Part::BsmLTurn, 1400); }
  if (has[int(Fn::BsmR)]) { add(Part::BsmRAdj, 1200); add(Part::BsmRApp, 1400); add(Part::BsmRTurn, 1400); }
  if (has[int(Fn::Abs)]) add(Part::Abs, 1600);
  if (has[int(Fn::Vsc)]) add(Part::Vsc, 1600);
  if (has[int(Fn::Brake)]) add(Part::Brake, 1600);
  if (has[int(Fn::LdwL)]) add(Part::LdwL, 1600);
  if (has[int(Fn::LdwR)]) add(Part::LdwR, 1600);
  if (has[int(Fn::Dist)]) { add(Part::DistSweep, 3000); add(Part::DistFlash, 1600); }
  if (has[int(Fn::Shift)]) {
    add(Part::WarmSweep, 4200); add(Part::WarmFlash, 1800);
    if (c.oilGate) { add(Part::ColdSweep, 4200); add(Part::ColdFlash, 1800); }
  }
  add(Part::Walk, 1400);
  return s;
}
// Fills px for time t since the demo started (loops). Returns the part name.
inline const char* show(const Settings& c, uint32_t t, Rgb* px) {
  const Show s = showScript(c);
  t %= s.length;
  unsigned p = 0;
  while (t >= s.ms[p]) { t -= s.ms[p]; ++p; }
  const Part part = s.parts[p];
  const uint32_t ms = s.ms[p];
  Inputs in;
  in.turnL = part == Part::TurnL || part == Part::BsmLTurn;
  in.turnR = part == Part::TurnR || part == Part::BsmRTurn;
  in.bsmLAdj = part == Part::BsmLAdj || part == Part::BsmLTurn;
  in.bsmLApp = part == Part::BsmLApp;
  in.bsmRAdj = part == Part::BsmRAdj || part == Part::BsmRTurn;
  in.bsmRApp = part == Part::BsmRApp;
  in.abs = part == Part::Abs;
  in.vsc = part == Part::Vsc;
  in.brake = part == Part::Brake || part == Part::DistFlash;
  in.ldwL = part == Part::LdwL;
  in.ldwR = part == Part::LdwR;
  if (part == Part::DistSweep) {
    const float f = std::fmin(1.f, float(t) / (float(ms) * .85f));
    const int lo = int(c.distFlash) + 1;
    const int hi = int(c.distStart);
    int d = hi - int(std::floor(float(hi >= lo ? hi - lo + 1 : 1) * f));
    if (d < lo) d = lo;
    in.dist = uint8_t(d);
  } else if (part == Part::DistFlash) {
    in.dist = c.distFlash;
  }
  const Steps st = steps(c);
  const bool coldPart = part == Part::ColdSweep || part == Part::ColdFlash;
  in.oilC = float(c.oilTarget + (coldPart ? -20 : 20));
  const int32_t flash = coldPart ? c.coldFlashRpm : c.flashRpm;
  if (part == Part::WarmSweep || part == Part::ColdSweep) {
    const float from = float(stepRpm(c, coldPart, 0, st.count) - 400);
    const float f = std::fmin(1.f, float(t) / (float(ms) * .85f));
    in.rpm = from + (float(flash) - from) * f;
  } else if (part == Part::WarmFlash || part == Part::ColdFlash) in.rpm = float(flash + 100);
  else in.rpm = 0.f;
  render(c, in, t, px);
  if (part == Part::Walk) {
    const unsigned walk = unsigned(t / (ms / (c.count ? c.count : 1)));
    for (unsigned i = 0; i < kMax; ++i) px[i] = i == walk && i < c.count ? Rgb{255, 255, 255} : Rgb{};
  }
  return partName(part);
}

// ---------- power-on startup animation (v0.5.25): 1-by-1 Stack -> Impact Red ----------
// 0..780 ms:    Two crisp yellow-amber dynamic sweeps (center -> edges)
// 780..1150:    Blank pause
// 1150..2610:   10 accelerating 1-by-1 single-LED pairs (1 L + 1 R) at medium white (~38%) stacking center->out
// 2610..3010:   Single 100% white L+R pair races inward (edges -> middle)
// 3010..3450:   Zero delay on impact -> explodes straight outward (middle -> edges) in 100% PURE RED
// 3450..3610:   Full-red brief hold
// 3610..4050:   Smooth quadratic dim-off to black
constexpr uint32_t kBootAnimMs = 4050;

inline bool renderBoot(uint32_t t, unsigned count, Rgb* px) {
  for (unsigned i = 0; i < kMax; ++i) px[i] = Rgb{};
  if (t >= kBootAnimMs) return false;
  const unsigned n = count < 1 ? 1 : (count > kMax ? kMax : count);
  const unsigned half = (n + 1) / 2;
  auto clamp01 = [](float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); };
  auto scaleC = [](Rgb c, float k) {
    return Rgb{uint8_t(std::lround(c.r * k)), uint8_t(std::lround(c.g * k)), uint8_t(std::lround(c.b * k))};
  };
  auto mixC = [](Rgb a, Rgb b, float u) {
    return Rgb{
      uint8_t(std::lround(a.r + (b.r - a.r) * u)),
      uint8_t(std::lround(a.g + (b.g - a.g) * u)),
      uint8_t(std::lround(a.b + (b.b - a.b) * u))
    };
  };
  auto setSym = [&](unsigned s, Rgb col) {
    if (s < half) {
      px[s] = col;
      px[n - 1 - s] = col;
    }
  };
  const Rgb amber{255, 145, 0}, medW{96, 96, 96}, fullW{255, 255, 255}, fullR{255, 0, 0};

  if (t < 780) {
    int32_t lt = -1;
    if (t < 280) lt = int32_t(t);
    else if (t >= 500) lt = int32_t(t - 500);
    if (lt >= 0) {
      const float sweepU = clamp01(float(lt) / 150.f);
      const float fadeOut = lt > 220 ? clamp01(1.f - float(lt - 220) / 60.f) : 1.f;
      const float denom = half > 1 ? float(half - 1) : 1.f;
      for (unsigned s = 0; s < half; ++s) {
        const float fromCenter = float(half - 1 - s) / denom;
        if (fromCenter <= sweepU) {
          const float edge = clamp01((sweepU - fromCenter) * 8.f + 0.35f);
          setSym(s, scaleC(amber, edge * fadeOut));
        }
      }
    }
    return true;
  }
  if (t < 1150) return true;

  const uint32_t dt = t - 1150;
  if (dt < 1460) {
    static const uint16_t kDurs[10] = {250, 215, 185, 160, 138, 120, 102, 88, 74, 62};
    static const uint16_t kStarts[10] = {0, 250, 465, 650, 810, 948, 1068, 1170, 1258, 1332};
    const unsigned stepsN = half;
    for (unsigned b = 0; b < stepsN; ++b) {
      const uint32_t st = uint32_t(kStarts[b]) * 1394u / (stepsN == 10 ? 1394u : uint32_t(kStarts[stepsN - 1] + kDurs[stepsN - 1]));
      const uint32_t du = uint32_t(kDurs[b]) * 1394u / (stepsN == 10 ? 1394u : uint32_t(kStarts[stepsN - 1] + kDurs[stepsN - 1]));
      const unsigned targetS = half - 1 - b;
      if (dt >= st + du) {
        setSym(targetS, medW);
      } else if (dt >= st && du > 0) {
        const float u = float(dt - st) / float(du);
        const float eased = u * u * (3.f - 2.f * u);
        const float pos = -0.5f + eased * (float(targetS) + 0.5f);
        for (unsigned s = 0; s <= targetS; ++s) {
          const float d = std::fabs(float(s) - pos);
          if (d < 0.85f) {
            const float k = clamp01(1.f - d / 0.85f);
            const Rgb cur = px[s];
            const Rgb cand = scaleC(medW, k);
            setSym(s, Rgb{cur.r > cand.r ? cur.r : cand.r,
                          cur.g > cand.g ? cur.g : cand.g,
                          cur.b > cand.b ? cur.b : cand.b});
          }
        }
      }
    }
    return true;
  }
  if (dt < 1860) {
    for (unsigned s = 0; s < half; ++s) setSym(s, medW);
    const float u = float(dt - 1460) / 400.f;
    const float eased = u < 0.5f ? 2.f * u * u : 1.f - std::pow(-2.f * u + 2.f, 2.f) * 0.5f;
    const float head = eased * float(half > 1 ? half - 1 : 0);
    for (unsigned s = 0; s < half; ++s) {
      const float d = std::fabs(float(s) - head);
      if (d < 0.95f) setSym(s, mixC(medW, fullW, clamp01(1.f - d / 0.95f)));
    }
    return true;
  }
  if (dt < 2300) {
    const float u = float(dt - 1860) / 440.f;
    const float eased = 1.f - std::pow(1.f - u, 2.2f);
    const float radius = eased * (float(half) + 0.2f);
    for (unsigned s = 0; s < half; ++s) {
      const float distFromMid = float(half - 1 - s);
      if (distFromMid <= radius - 0.8f) setSym(s, fullR);
      else if (distFromMid <= radius + 0.6f) setSym(s, mixC(medW, fullR, clamp01((radius + 0.6f - distFromMid) / 1.4f)));
      else setSym(s, medW);
    }
    return true;
  }
  if (dt < 2460) {
    for (unsigned s = 0; s < half; ++s) setSym(s, fullR);
    return true;
  }
  const float u = clamp01(float(dt - 2460) / 440.f);
  const float k = std::pow(1.f - u, 1.8f);
  const Rgb col = scaleC(fullR, k);
  for (unsigned s = 0; s < half; ++s) setSym(s, col);
  return true;
}

// ---------- text form: one line, stored in NVS and sent by the phone page ----------
// v=1&name=Track&n=20&fn=LA0SSSSSSSSSSSSSS0VR&own=,,,...&turn=00FF00&abs=2E7BFF&vsc=FFB000&hz=15,0,30
// &dir=out&group=2&bands=6:00FF00,6:FFD500,2:E0323C&fa=A64DFF&fb=FFFFFF&fhz=8&rpm=7000,250&oil=1,80
// &cold=4500,150&bright=25,square
// A colour is six hex digits, "rb" for rainbow, or empty for none. Every key is required, once.
inline char fnChar(Fn f) { return "0SAVLRbBKDlr"[int(f)]; }
inline const char* dirName(Dir d) { static const char* n[] = {"ltr", "rtl", "out", "in"}; return n[int(d)]; }
inline const char* curveName(Curve c) { static const char* n[] = {"linear", "square", "cube"}; return n[int(c)]; }
inline const char* styleName(Style s) { return s == Style::Fill4k ? "fill" : "prog"; }
inline bool nameChar(char ch) {
  return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == ' ' || ch == '-';
}

inline size_t colourText(const Colour& c, char* out) {
  if (c.kind == Kind::None) { out[0] = 0; return 0; }
  if (c.kind == Kind::Rainbow) { out[0] = 'r'; out[1] = 'b'; out[2] = 0; return 2; }
  std::snprintf(out, 7, "%02X%02X%02X", c.rgb.r, c.rgb.g, c.rgb.b);
  return 6;
}
// Returns the length, 0 if it does not fit.
inline size_t encode(const Settings& s, char* out, size_t cap) {
  size_t n = 0;
  bool ok = true;
  auto add = [&](const char* fmt, auto... args) {
    if (!ok) return;
    const int w = std::snprintf(out + n, cap - n, fmt, args...);
    if (w < 0 || size_t(w) >= cap - n) { ok = false; return; }
    n += size_t(w);
  };
  char name[kNameMax + 1]; size_t k = 0;
  for (; s.name[k] && k < kNameMax; ++k) name[k] = s.name[k] == ' ' ? '+' : s.name[k];
  name[k] = 0;
  char fn[kMax + 1]; for (unsigned i = 0; i < s.count; ++i) fn[i] = fnChar(s.fn[i]); fn[s.count] = 0;
  add("v=1&name=%s&n=%u&fn=%s&own=", name, unsigned(s.count), fn);
  char c[8];
  for (unsigned i = 0; i < s.count; ++i) { colourText(s.own[i], c); add("%s%s", i ? "," : "", c); }
  char t1[8], t2[8], t3[8];
  colourText(s.turn, t1); colourText(s.abs, t2); colourText(s.vsc, t3);
  add("&turn=%s&abs=%s&vsc=%s&hz=%u,%u,%u&dir=%s&group=%u&bands=", t1, t2, t3, unsigned(s.turnHz10),
      unsigned(s.absHz10), unsigned(s.vscHz10), dirName(s.dir), unsigned(s.group));
  for (unsigned i = 0; i < s.bandCount; ++i) { colourText(s.bands[i].c, c); add("%s%u:%s", i ? "," : "", unsigned(s.bands[i].n), c); }
  colourText(s.flashA, t1); colourText(s.flashB, t2);
  add("&fa=%s&fb=%s&fhz=%u&rpm=%u,%u&oil=%u,%d&cold=%u,%u&bright=%u,%s&style=%s,%u&adapt=%u,%u,%u&boot=%u",
      t1, t2, unsigned(s.flashHz),
      unsigned(s.flashRpm), unsigned(s.stepRpm), s.oilGate ? 1u : 0u, int(s.oilTarget), unsigned(s.coldFlashRpm),
      unsigned(s.coldStepRpm), unsigned(s.ratio), curveName(s.curve),
      styleName(s.style), unsigned(s.fillEndRpm), s.adaptive ? 1u : 0u,
      unsigned(s.downWarnRpm), unsigned(s.downLimitRpm), s.bootAnim ? 1u : 0u);
  colourText(s.brake, t1);
  add("&brk=%s,%u", t1, unsigned(s.brakeHz10));
  colourText(s.bsmAdj, t1); colourText(s.bsmApp, t2); colourText(s.bsmTurn, t3);
  add("&bsm=%s,%u,%s,%u,%s,%u", t1, unsigned(s.bsmAdjHz10), t2, unsigned(s.bsmAppHz10), t3, unsigned(s.bsmTurnHz10));
  add("&dist=%s,%u,%u,%u,%u&dbands=", dirName(s.distDir), unsigned(s.distGroup), unsigned(s.distStart),
      unsigned(s.distFlash), s.distBrakeFlash ? 1u : 0u);
  for (unsigned i = 0; i < s.distBandCount; ++i) { colourText(s.distBands[i].c, c); add("%s%u:%s", i ? "," : "", unsigned(s.distBands[i].n), c); }
  colourText(s.distFlashA, t1); colourText(s.distFlashB, t2);
  add("&dfl=%s,%s,%u", t1, t2, unsigned(s.distFlashHz));
  colourText(s.ldw, t1);
  add("&ldw=%s,%u&g1f=%u", t1, unsigned(s.ldwHz10), s.firstGearLead ? 1u : 0u);
  return ok ? n : 0;
}

namespace detail {
struct Span { const char* p; size_t n; };
inline bool eq(Span s, const char* w) { return std::strlen(w) == s.n && !std::strncmp(s.p, w, s.n); }
inline int hexDigit(char ch) {
  return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1;
}
inline bool colour(Span s, Colour& c, bool allowNone) {
  if (!s.n) { c = Colour{}; return allowNone; }
  if (eq(s, "rb")) { c = Colour::rainbow(); return true; }
  if (s.n != 6) return false;
  uint32_t v = 0;
  for (size_t i = 0; i < 6; ++i) { const int d = hexDigit(s.p[i]); if (d < 0) return false; v = v * 16 + uint32_t(d); }
  c = Colour::hex(v);
  return true;
}
inline bool number(Span s, long lo, long hi, long& v) {
  if (!s.n || s.n > 6) return false;
  bool neg = false; size_t i = 0;
  if (s.p[0] == '-') { neg = true; i = 1; if (s.n == 1) return false; }
  long x = 0;
  for (; i < s.n; ++i) { if (s.p[i] < '0' || s.p[i] > '9') return false; x = x * 10 + (s.p[i] - '0'); }
  v = neg ? -x : x;
  return v >= lo && v <= hi;
}
// Splits s at ',' into up to max parts; returns the count, or -1 if there are more.
inline int split(Span s, Span* parts, int max) {
  int n = 0; size_t start = 0;
  for (size_t i = 0; i <= s.n; ++i) if (i == s.n || s.p[i] == ',') {
    if (n == max) return -1;
    parts[n++] = Span{s.p + start, i - start}; start = i + 1;
  }
  return n;
}
inline bool hz10(long v) { return v == 0 || v == 15 || v == 30 || v == 60; }
}  // namespace detail

// Parses a whole text form into out. On any error out is unchanged and false is returned.
inline bool decode(const char* text, size_t length, Settings& out) {
  using namespace detail;
  static const char* keys[] = {"v", "name", "n", "fn", "own", "turn", "abs", "vsc", "hz", "dir", "group",
                               "bands", "fa", "fb", "fhz", "rpm", "oil", "cold", "bright", "style", "adapt", "boot",
                               "brk", "bsm", "dist", "dbands", "dfl", "ldw", "g1f"};
  constexpr unsigned kKeys = sizeof(keys) / sizeof(keys[0]);
  constexpr unsigned kRequired = 19;   // style, adapt, boot & safety keys are optional for backwards compatibility with saved v=1 NVS
  if (!text || !length || length >= kTextMax) return false;
  Span val[kKeys]{}; bool seen[kKeys]{};
  size_t i = 0;
  while (i < length) {
    size_t e = i; while (e < length && text[e] != '&') ++e;
    size_t q = i; while (q < e && text[q] != '=') ++q;
    if (q == e) return false;
    const Span key{text + i, q - i};
    unsigned k = 0; while (k < kKeys && !eq(key, keys[k])) ++k;
    if (k == kKeys || seen[k]) return false;
    seen[k] = true; val[k] = Span{text + q + 1, e - q - 1};
    i = e + 1;
    if (e + 1 == length) return false;   // trailing '&'
  }
  for (unsigned k = 0; k < kRequired; ++k) if (!seen[k]) return false;
  Settings s{};
  long v;
  if (!eq(val[0], "1")) return false;
  // name
  if (!val[1].n || val[1].n > kNameMax) return false;
  for (size_t j = 0; j < val[1].n; ++j) {
    const char ch = val[1].p[j] == '+' ? ' ' : val[1].p[j];
    if (!nameChar(ch)) return false;
    s.name[j] = ch;
  }
  s.name[val[1].n] = 0;
  if (!number(val[2], 1, kMax, v)) return false;
  s.count = uint8_t(v);
  if (val[3].n != s.count) return false;
  for (unsigned j = 0; j < s.count; ++j) {
    const char* p = std::strchr("0SAVLRbBKDlr", val[3].p[j]);
    if (!p || !*p) return false;
    s.fn[j] = Fn(p - "0SAVLRbBKDlr");
  }
  Span parts[kMax];
  if (split(val[4], parts, kMax) != int(s.count)) return false;
  for (unsigned j = 0; j < s.count; ++j) if (!colour(parts[j], s.own[j], true)) return false;
  if (!colour(val[5], s.turn, false) || !colour(val[6], s.abs, false) || !colour(val[7], s.vsc, false)) return false;
  if (split(val[8], parts, 3) != 3) return false;
  uint8_t* hz[] = {&s.turnHz10, &s.absHz10, &s.vscHz10};
  for (int j = 0; j < 3; ++j) {
    if (!number(parts[j], 0, kTurnSync, v)) return false;
    if (!(hz10(v) || (j == 0 && v == kTurnSync))) return false;
    *hz[j] = uint8_t(v);
  }
  unsigned d = 0; while (d < 4 && !eq(val[9], dirName(Dir(d)))) ++d;
  if (d == 4) return false;
  s.dir = Dir(d);
  if (!number(val[10], 1, 6, v)) return false;
  s.group = uint8_t(v);
  const bool sym = s.dir == Dir::Out || s.dir == Dir::In;
  if (sym ? (s.group % 2 != 0) : s.group > 4) return false;
  if (val[11].n) {
    Span b[kBands];
    const int nb = split(val[11], b, kBands);
    if (nb < 1) return false;
    for (int j = 0; j < nb; ++j) {
      size_t c = 0; while (c < b[j].n && b[j].p[c] != ':') ++c;
      if (c == b[j].n || !number(Span{b[j].p, c}, 1, kMax, v)) return false;
      s.bands[j].n = uint8_t(v);
      if (!colour(Span{b[j].p + c + 1, b[j].n - c - 1}, s.bands[j].c, false)) return false;
    }
    s.bandCount = uint8_t(nb);
  }
  if (!colour(val[12], s.flashA, false) || !colour(val[13], s.flashB, true)) return false;
  if (!number(val[14], 0, 12, v) || (v != 0 && v != 4 && v != 8 && v != 12)) return false;
  s.flashHz = uint8_t(v);
  long a, b2;
  if (split(val[15], parts, 2) != 2 || !number(parts[0], 1000, 9000, a) || !number(parts[1], 25, 2000, b2)) return false;
  s.flashRpm = uint16_t(a); s.stepRpm = uint16_t(b2);
  if (split(val[16], parts, 2) != 2 || !number(parts[0], 0, 1, a) || !number(parts[1], 20, 150, b2)) return false;
  s.oilGate = a == 1; s.oilTarget = int16_t(b2);
  if (split(val[17], parts, 2) != 2 || !number(parts[0], 1000, 9000, a) || !number(parts[1], 25, 2000, b2)) return false;
  s.coldFlashRpm = uint16_t(a); s.coldStepRpm = uint16_t(b2);
  if (split(val[18], parts, 2) != 2 || !number(parts[0], 5, 100, a)) return false;
  s.ratio = uint8_t(a);
  unsigned cv = 0; while (cv < 3 && !eq(parts[1], curveName(Curve(cv)))) ++cv;
  if (cv == 3) return false;
  s.curve = Curve(cv);
  if (seen[19]) {
    if (split(val[19], parts, 2) != 2 || !number(parts[1], 1500, 8000, a)) return false;
    if (eq(parts[0], "prog")) s.style = Style::Prog;
    else if (eq(parts[0], "fill")) s.style = Style::Fill4k;
    else return false;
    s.fillEndRpm = uint16_t(a);
  }
  if (seen[20]) {
    long c2;
    if (split(val[20], parts, 3) != 3 || !number(parts[0], 0, 1, a) ||
        !number(parts[1], 2000, 8500, b2) || !number(parts[2], 2500, 9000, c2) || b2 > c2) return false;
    s.adaptive = a == 1; s.downWarnRpm = uint16_t(b2); s.downLimitRpm = uint16_t(c2);
  }
  if (seen[21]) {
    if (!number(val[21], 0, 1, a)) return false;
    s.bootAnim = a == 1;
  }
  if (seen[22]) {
    if (split(val[22], parts, 2) != 2 || !colour(parts[0], s.brake, false) ||
        !number(parts[1], 0, 60, a) || !hz10(a)) return false;
    s.brakeHz10 = uint8_t(a);
  }
  if (seen[23]) {
    if (split(val[23], parts, 6) != 6 ||
        !colour(parts[0], s.bsmAdj, true) || !number(parts[1], 0, 60, a) || !hz10(a) ||
        !colour(parts[2], s.bsmApp, true) || !number(parts[3], 0, 60, b2) || !hz10(b2)) return false;
    long c2;
    if (!colour(parts[4], s.bsmTurn, true) || !number(parts[5], 0, 60, c2) || !hz10(c2)) return false;
    s.bsmAdjHz10 = uint8_t(a); s.bsmAppHz10 = uint8_t(b2); s.bsmTurnHz10 = uint8_t(c2);
  }
  if (seen[24]) {
    long c2, d2;
    if (split(val[24], parts, 5) != 5) return false;
    unsigned dd = 0; while (dd < 4 && !eq(parts[0], dirName(Dir(dd)))) ++dd;
    if (dd == 4 || !number(parts[1], 1, 6, a)) return false;
    const bool dsym = Dir(dd) == Dir::Out || Dir(dd) == Dir::In;
    if (dsym ? (a % 2 != 0) : a > 4) return false;
    if (!number(parts[2], 2, 14, b2) || !number(parts[3], 1, 14, c2) || c2 > b2 ||
        !number(parts[4], 0, 1, d2)) return false;
    s.distDir = Dir(dd); s.distGroup = uint8_t(a);
    s.distStart = uint8_t(b2); s.distFlash = uint8_t(c2);
    s.distBrakeFlash = d2 == 1;
  }
  if (seen[25]) {
    s.distBandCount = 0;
    if (val[25].n) {
      Span b[kBands];
      const int nb = split(val[25], b, kBands);
      if (nb < 1) return false;
      for (int j = 0; j < nb; ++j) {
        size_t c = 0; while (c < b[j].n && b[j].p[c] != ':') ++c;
        if (c == b[j].n || !number(Span{b[j].p, c}, 1, kMax, v)) return false;
        s.distBands[j].n = uint8_t(v);
        if (!colour(Span{b[j].p + c + 1, b[j].n - c - 1}, s.distBands[j].c, false)) return false;
      }
      s.distBandCount = uint8_t(nb);
    }
  }
  if (seen[26]) {
    if (split(val[26], parts, 3) != 3 || !colour(parts[0], s.distFlashA, false) ||
        !colour(parts[1], s.distFlashB, true) || !number(parts[2], 0, 12, a) ||
        (a != 0 && a != 4 && a != 8 && a != 12)) return false;
    s.distFlashHz = uint8_t(a);
  }
  if (seen[27]) {
    if (split(val[27], parts, 2) != 2 || !colour(parts[0], s.ldw, false) ||
        !number(parts[1], 0, 60, a) || !hz10(a)) return false;
    s.ldwHz10 = uint8_t(a);
  }
  if (seen[28]) {
    if (!number(val[28], 0, 1, a)) return false;
    s.firstGearLead = a == 1;
  }
  out = s;
  return true;
}
inline bool decode(const char* text, Settings& out) { return text && decode(text, std::strlen(text), out); }

}  // namespace ledcfg
