#pragma once
// Shift light LED settings (v0.5.22): what each LED does, the shift light steps and colours,
// the RPM points, brightness and four presets. Port of tools/phone-leds.html; same model,
// same frames. Pure code: the LILYGO sketch stores the text form in NVS and sends the frames over SPI.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "shift_light.h"

namespace ledcfg {
using shiftlight::Rgb;

constexpr unsigned kMax = 20;       // maximum LEDs a setting can describe
constexpr unsigned kBands = 8;      // colour bands in lighting order
constexpr unsigned kSlots = 4;      // presets kept on the board
constexpr unsigned kNameMax = 16;
constexpr size_t kTextMax = 512;    // longest text form, with room to spare (20 own colours: 140 chars)

enum class Fn : uint8_t { Off, Shift, Abs, Vsc, TurnL, TurnR };
enum class Dir : uint8_t { Ltr, Rtl, Out, In };
enum class Curve : uint8_t { Linear, Square, Cube };
enum class Kind : uint8_t { None, Rgb, Rainbow };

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
  char name[kNameMax + 1] = "Track";
  uint8_t count = 20;
  Fn fn[kMax]{};
  Colour own[kMax]{};                 // a colour set on one LED; None uses its function's colour
  Colour turn, abs, vsc;              // function colours
  uint8_t turnHz10 = 15, absHz10 = 0, vscHz10 = 30;   // flash while active, tenths of Hz; 0 = constant
  Dir dir = Dir::Out;
  uint8_t group = 2;                  // LEDs per step: 1-4 one way, 2/4/6 for outside in and inside out
  uint8_t bandCount = 0;
  Band bands[kBands]{};
  Colour flashA, flashB;              // alternate at the shift point; flashB may be None
  uint8_t flashHz = 8;                // 0 = steady flashA
  uint16_t flashRpm = 7000, stepRpm = 250;     // warm: flash RPM, each step one interval below the last
  bool oilGate = true;                // below oilTarget (or with no oil reading) use the cold points
  int16_t oilTarget = 80;
  uint16_t coldFlashRpm = 4500, coldStepRpm = 150;
  uint8_t ratio = 25;                 // LED brightness at full knob, percent of full colour
  Curve curve = Curve::Square;
};

// 20 LEDs: turn, ABS, gap, 14 shift, gap, VSC, turn. Fewer than 8: all shift.
inline void standardLayout(Settings& s, unsigned n) {
  s.count = uint8_t(n < 1 ? 1 : n > kMax ? kMax : n);
  for (unsigned i = 0; i < kMax; ++i) { s.fn[i] = Fn::Off; s.own[i] = Colour{}; }
  for (unsigned i = 0; i < s.count; ++i) s.fn[i] = Fn::Shift;
  if (s.count >= 8) {
    const unsigned n1 = s.count - 1;
    s.fn[0] = Fn::TurnL; s.fn[1] = Fn::Abs; s.fn[2] = Fn::Off;
    s.fn[n1 - 2] = Fn::Off; s.fn[n1 - 1] = Fn::Vsc; s.fn[n1] = Fn::TurnR;
  }
}
inline Settings defaults() {
  Settings s;
  standardLayout(s, 20);
  s.turn = Colour::hex(0x00FF00); s.abs = Colour::hex(0x2E7BFF); s.vsc = Colour::hex(0xFFB000);
  s.bandCount = 3;
  s.bands[0] = {6, Colour::hex(0x00FF00)}; s.bands[1] = {6, Colour::hex(0xFFD500)}; s.bands[2] = {2, Colour::hex(0xE0323C)};
  s.flashA = Colour::hex(0xA64DFF); s.flashB = Colour::hex(0xFFFFFF);
  return s;
}
inline Settings streetPreset() {
  Settings s = defaults();
  setText(s.name, "Street");
  for (unsigned i = 0; i < 20; ++i) s.fn[i] = Fn::Shift;
  s.fn[0] = Fn::TurnL; s.fn[19] = Fn::TurnR;
  s.dir = Dir::Ltr; s.group = 1; s.bandCount = 3;
  s.bands[0] = {12, Colour::hex(0x00FF00)}; s.bands[1] = {4, Colour::hex(0xFFD500)}; s.bands[2] = {2, Colour::hex(0xE0323C)};
  s.flashA = Colour::hex(0xE0323C); s.flashB = Colour{}; s.flashHz = 4;
  s.stepRpm = 100; s.ratio = 15;
  return s;
}
inline Settings rainbowPreset() {
  Settings s = defaults();
  setText(s.name, "Rainbow");
  s.dir = Dir::In; s.bandCount = 1; s.bands[0] = {14, Colour::rainbow()};
  s.flashA = Colour::rainbow(); s.flashB = Colour::hex(0xFFFFFF);
  return s;
}

// ---------- the shift light model ----------
// LED indices in the order they light, grouped into steps. Returns the step count; order[] gets the LEDs,
// stepEnd[k] is one past the last entry of step k.
struct Steps { uint8_t order[kMax]; uint8_t stepEnd[kMax]; unsigned count = 0, leds = 0; };
inline Steps steps(const Settings& c) {
  Steps r;
  uint8_t s[kMax]; unsigned n = 0;
  for (unsigned i = 0; i < c.count; ++i) if (c.fn[i] == Fn::Shift) s[n++] = uint8_t(i);
  const unsigned g = c.group ? c.group : 1;
  if (c.dir == Dir::Ltr || c.dir == Dir::Rtl) {
    for (unsigned i = 0; i < n; ++i) r.order[i] = c.dir == Dir::Ltr ? s[i] : s[n - 1 - i];
    for (unsigned i = 0; i < n; i += g) r.stepEnd[r.count++] = uint8_t(i + g < n ? i + g : n);
  } else {
    // pairs from the outside in; "In" lights them from the middle out
    uint8_t pa[kMax], pb[kMax]; bool single[kMax]; unsigned pairs = 0;
    for (int a = 0, b = int(n) - 1; a <= b; ++a, --b) { pa[pairs] = s[a]; pb[pairs] = s[b]; single[pairs] = a == b; ++pairs; }
    const unsigned per = g / 2 ? g / 2 : 1;
    unsigned k = 0;
    for (unsigned p = 0; p < pairs; ++p) {
      const unsigned q = c.dir == Dir::Out ? p : pairs - 1 - p;
      r.order[k++] = pa[q];
      if (!single[q]) r.order[k++] = pb[q];
      if ((p + 1) % per == 0 || p + 1 == pairs) r.stepEnd[r.count++] = uint8_t(k);
    }
  }
  r.leds = n;
  return r;
}
// The RPM where step k lights: the last step one interval below the flash RPM.
inline int32_t stepRpm(const Settings& c, bool cold, unsigned k, unsigned stepCount) {
  const int32_t flash = cold ? c.coldFlashRpm : c.flashRpm, step = cold ? c.coldStepRpm : c.stepRpm;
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
};
// Indicator functions: constant, or flashing at their own rate while active.
inline bool flashOn(uint8_t hz10, uint32_t t) { return !hz10 || (uint64_t(t) * hz10 / 5000) % 2 == 0; }

// Fills px[0..kMax) at full colour for time t (ms); LEDs past count stay off. The caller scales it.
inline void render(const Settings& c, const Inputs& in, uint32_t t, Rgb* px) {
  Colour col[kMax]{};
  const Steps st = steps(c);
  if (std::isfinite(in.rpm) && st.count) {
    const bool cd = cold(c, in.oilC);
    const int32_t flash = cd ? c.coldFlashRpm : c.flashRpm;
    const bool atFlash = in.rpm >= float(flash);
    unsigned lit = 0;
    for (unsigned k = 0; k < st.count; ++k) if (in.rpm >= float(stepRpm(c, cd, k, st.count))) ++lit;
    const bool phaseA = !c.flashHz || (uint64_t(t) * c.flashHz / 500) % 2 == 0;
    // band colour of each shift LED, counted in lighting order
    unsigned k = 0, step = 0;
    for (unsigned j = 0; j < st.leds; ++j) {
      while (step < st.count && j >= st.stepEnd[step]) ++step;
      const unsigned i = st.order[j];
      if (atFlash) col[i] = phaseA ? c.flashA : c.flashB;
      else if (step < lit) {
        Colour b = c.bandCount ? c.bands[c.bandCount - 1].c : Colour::hex(0xFFFFFF);
        unsigned acc = 0;
        for (unsigned q = 0; q < c.bandCount; ++q) { acc += c.bands[q].n; if (k < acc) { b = c.bands[q].c; break; } }
        col[i] = c.own[i].kind != Kind::None ? c.own[i] : b;
      }
      ++k;
    }
  }
  for (unsigned i = 0; i < c.count; ++i) {
    const Fn f = c.fn[i];
    const Colour* fc = nullptr; uint8_t hz = 0; bool active = false;
    if (f == Fn::TurnL || f == Fn::TurnR) { active = f == Fn::TurnL ? in.turnL : in.turnR; fc = &c.turn; hz = c.turnHz10; }
    else if (f == Fn::Abs) { active = in.abs; fc = &c.abs; hz = c.absHz10; }
    else if (f == Fn::Vsc) { active = in.vsc; fc = &c.vsc; hz = c.vscHz10; }
    if (fc && active) col[i] = flashOn(hz, t) ? (c.own[i].kind != Kind::None ? c.own[i] : *fc) : Colour{};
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
enum class Part : uint8_t { TurnL, TurnR, Abs, Vsc, WarmSweep, WarmFlash, ColdSweep, ColdFlash, Walk };
inline const char* partName(Part p) {
  static const char* names[] = {"turn L", "turn R", "abs", "vsc", "warm sweep", "warm flash", "cold sweep", "cold flash", "walk"};
  return names[int(p)];
}
struct Show { Part parts[9]; uint16_t ms[9]; unsigned count = 0; uint32_t length = 0; };
inline Show showScript(const Settings& c) {
  Show s;
  bool has[6]{};
  for (unsigned i = 0; i < c.count; ++i) has[int(c.fn[i])] = true;
  auto add = [&s](Part p, uint16_t ms) { s.parts[s.count] = p; s.ms[s.count++] = ms; s.length += ms; };
  if (has[int(Fn::TurnL)]) add(Part::TurnL, 2200);
  if (has[int(Fn::TurnR)]) add(Part::TurnR, 2200);
  if (has[int(Fn::Abs)]) add(Part::Abs, 1600);
  if (has[int(Fn::Vsc)]) add(Part::Vsc, 1600);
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
  in.turnL = part == Part::TurnL; in.turnR = part == Part::TurnR; in.abs = part == Part::Abs; in.vsc = part == Part::Vsc;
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

// ---------- text form: one line, stored in NVS and sent by the phone page ----------
// v=1&name=Track&n=20&fn=LA0SSSSSSSSSSSSSS0VR&own=,,,...&turn=00FF00&abs=2E7BFF&vsc=FFB000&hz=15,0,30
// &dir=out&group=2&bands=6:00FF00,6:FFD500,2:E0323C&fa=A64DFF&fb=FFFFFF&fhz=8&rpm=7000,250&oil=1,80
// &cold=4500,150&bright=25,square
// A colour is six hex digits, "rb" for rainbow, or empty for none. Every key is required, once.
inline char fnChar(Fn f) { return "0SAVLR"[int(f)]; }
inline const char* dirName(Dir d) { static const char* n[] = {"ltr", "rtl", "out", "in"}; return n[int(d)]; }
inline const char* curveName(Curve c) { static const char* n[] = {"linear", "square", "cube"}; return n[int(c)]; }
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
  add("&fa=%s&fb=%s&fhz=%u&rpm=%u,%u&oil=%u,%d&cold=%u,%u&bright=%u,%s", t1, t2, unsigned(s.flashHz),
      unsigned(s.flashRpm), unsigned(s.stepRpm), s.oilGate ? 1u : 0u, int(s.oilTarget), unsigned(s.coldFlashRpm),
      unsigned(s.coldStepRpm), unsigned(s.ratio), curveName(s.curve));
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
                               "bands", "fa", "fb", "fhz", "rpm", "oil", "cold", "bright"};
  constexpr unsigned kKeys = sizeof(keys) / sizeof(keys[0]);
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
  for (bool s : seen) if (!s) return false;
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
    const char* p = std::strchr("0SAVLR", val[3].p[j]);
    if (!p || !*p) return false;
    s.fn[j] = Fn(p - "0SAVLR");
  }
  Span parts[kMax];
  if (split(val[4], parts, kMax) != int(s.count)) return false;
  for (unsigned j = 0; j < s.count; ++j) if (!colour(parts[j], s.own[j], true)) return false;
  if (!colour(val[5], s.turn, false) || !colour(val[6], s.abs, false) || !colour(val[7], s.vsc, false)) return false;
  if (split(val[8], parts, 3) != 3) return false;
  uint8_t* hz[] = {&s.turnHz10, &s.absHz10, &s.vscHz10};
  for (int j = 0; j < 3; ++j) { if (!number(parts[j], 0, 60, v) || !hz10(v)) return false; *hz[j] = uint8_t(v); }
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
  out = s;
  return true;
}
inline bool decode(const char* text, Settings& out) { return text && decode(text, std::strlen(text), out); }

}  // namespace ledcfg
