#pragma once
// APA102 shift light bench test, v0.5.4: brightness knob and LED demo patterns.
// Pure code: the LILYGO sketch reads the ADC and writes the SPI bytes; everything here runs on a PC too.
// Wiring: electronics/shift-light/README.md.
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace shiftlight {

constexpr uint8_t kKnobPin = 1;      // GPIO1, ADC1 channel 0, through 1 kOhm and 100 nF
constexpr uint8_t kDataPin = 11;     // GPIO11 -> TXB0104 A1 -> 68 Ohm -> DI
constexpr uint8_t kClockPin = 12;    // GPIO12 -> TXB0104 A2 -> 68 Ohm -> CI
constexpr uint32_t kSpiHz = 1000000; // bring-up clock; the TXB0104 and short leads allow more later
constexpr unsigned kLeds = 10;       // bench test strip
constexpr unsigned kSampleMs = 20;   // knob sampling period
constexpr float kSmoothMs = 100.f;   // knob smoothing time constant
constexpr float kKnobLowMv = 150.f;  // calibrated ends: below and above these the knob reads 0 and 1
constexpr float kKnobHighMv = 3000.f;// the S3 ADC saturates near 3.1 V at its highest attenuation
constexpr float kDeadband = 0.01f;   // ignore changes smaller than 1 % of the travel
constexpr float kLedCeiling = 0.25f; // LED colour scale at full knob: 0.25 * x^2 (bench limit until full-white current is measured)
constexpr float kFixedLedX = 0.5f;   // knob position assumed while the knob does not control brightness

struct Rgb { uint8_t r = 0, g = 0, b = 0; };

inline float clamp01(float v) { return v < 0.f ? 0.f : v > 1.f ? 1.f : v; }

// Knob position 0..1 from millivolts, NAN when there is no reading.
inline float knobFraction(float mv) {
  if (!std::isfinite(mv)) return NAN;
  return clamp01((mv - kKnobLowMv) / (kKnobHighMv - kKnobLowMv));
}
// LCD backlight step 2..16 for knob position x (2 + round(14 x), halves up).
inline uint8_t lcdStep(float x) {
  return uint8_t(2 + int(std::floor(14.f * clamp01(x) + 0.5f)));
}
struct LcdDrive {
  uint8_t hw = 16;        // AW9364 hardware step 1..16
  uint16_t pxGain = 256;  // RGB565 framebuffer luminance multiplier 32..256 (256 = 100%, no pixel dimming)
};
// Perceptual full-range LCD drive for knob position x in [0, 1]:
// L(x) = 0.125 * 128^x spans 0.125..16.0 in AW9364-step units (128:1 range).
// x = 0 -> hw = 1, pxGain = 32 (dimmest readable night setting: 12.5% of hardware step 1).
// x ~ 0.43 -> hw = 1, pxGain = 256 (seamless hand-off to hardware steps 1..16).
// x = 1 -> hw = 16, pxGain = 256 (100% full brightness).
inline LcdDrive lcdKnobDrive(float x) {
  const float c = clamp01(x);
  const float target = 0.125f * std::pow(128.f, c);
  LcdDrive d;
  if (target >= 1.f) {
    const int step = int(std::floor(target + 0.5f));
    d.hw = uint8_t(step < 1 ? 1 : step > 16 ? 16 : step);
    d.pxGain = 256;
  } else {
    d.hw = 1;
    const int gain = int(std::floor(target * 256.f + 0.5f));
    d.pxGain = uint16_t(gain < 32 ? 32 : gain > 256 ? 256 : gain);
  }
  return d;
}
// Fast integer RGB565 framebuffer dimming pass; no-op when gain256 >= 256.
inline void dimFramebuffer(uint16_t* px, size_t n, uint16_t gain256) {
  if (gain256 >= 256) return;
  for (size_t i = 0; i < n; ++i) {
    const uint16_t c = px[i];
    if (!c) continue;
    const uint32_t r = (((c >> 11) & 31u) * gain256 + 128u) >> 8;
    const uint32_t g = (((c >> 5) & 63u) * gain256 + 128u) >> 8;
    const uint32_t b = ((c & 31u) * gain256 + 128u) >> 8;
    px[i] = uint16_t((r << 11) | (g << 5) | b);
  }
}
// LED colour scale 0..0.25 for knob position x. The minimum switches the LEDs off.
inline float ledScale(float x) {
  const float c = clamp01(x);
  return kLedCeiling * c * c;
}

// Exponential smoothing with a deadband, sampled every kSampleMs.
struct Knob {
  float mv = NAN;      // smoothed millivolts, NAN until the first sample
  float x = NAN;       // knob position after the deadband, NAN until the first sample
  void sample(float raw, float dtMs) {
    if (!std::isfinite(raw)) return;
    if (!std::isfinite(mv)) mv = raw;
    else mv += (raw - mv) * (dtMs / (kSmoothMs + dtMs));
    const float next = knobFraction(mv);
    // The ends always register, so the knob can reach exactly 0 and 1.
    if (!std::isfinite(x) || std::fabs(next - x) >= kDeadband || next == 0.f || next == 1.f) x = next;
  }
};

inline Rgb scaled(Rgb c, float s) {
  const float k = clamp01(s);
  auto f = [k](uint8_t v) { return uint8_t(std::floor(v * k + 0.5f)); };
  return Rgb{f(c.r), f(c.g), f(c.b)};
}

// APA102 frame: 4 zero bytes, per LED 0xE0|global (31) then blue, green, red, then the end frame
// (at least n/2 clock pulses, never less than 4 bytes). Returns the byte count, 0 if out is too small.
constexpr size_t frameBytes(unsigned n) { return 4 + 4 * size_t(n) + (n / 16 + 1 > 4 ? n / 16 + 1 : 4); }
inline size_t frame(const Rgb* px, unsigned n, uint8_t* out, size_t cap) {
  const size_t need = frameBytes(n);
  if (cap < need) return 0;
  size_t k = 0;
  for (int i = 0; i < 4; ++i) out[k++] = 0x00;
  for (unsigned i = 0; i < n; ++i) {
    out[k++] = 0xE0 | 31;
    out[k++] = px[i].b;
    out[k++] = px[i].g;
    out[k++] = px[i].r;
  }
  while (k < need) out[k++] = 0xFF;
  return k;
}

// One-click demo, repeated until stopped. Each step names what the LEDs should show, so a wrong
// colour order or a dead LED is easy to spot. Times in ms from the start of the demo.
enum class Step { Chase, Red, Green, Blue, Sweep, Flash, Rainbow, Gap };
struct StepSpan { Step step; uint32_t ms; const char* name; };
constexpr StepSpan kDemo[] = {
    {Step::Chase, 3000, "chase"},     // one white LED walks from the input end to the far end
    {Step::Red, 1500, "red"},         // all red
    {Step::Green, 1500, "green"},     // all green
    {Step::Blue, 1500, "blue"},       // all blue
    {Step::Sweep, 3000, "sweep"},     // shift light: fills green, yellow, red as rpm rises
    {Step::Flash, 1000, "flash"},     // all flash red at 8 Hz: shift now
    {Step::Rainbow, 4000, "rainbow"}, // moving rainbow
    {Step::Gap, 1000, "off"},         // all off before the next round
};
constexpr uint32_t demoLength() {
  return kDemo[0].ms + kDemo[1].ms + kDemo[2].ms + kDemo[3].ms + kDemo[4].ms + kDemo[5].ms + kDemo[6].ms + kDemo[7].ms;
}

inline Rgb wheel(float h) {   // hue 0..1 at full saturation
  h -= std::floor(h);
  const float s = h * 6.f;
  const int i = int(s) % 6;
  const float f = s - std::floor(s);
  const uint8_t up = uint8_t(255.f * f + 0.5f), down = uint8_t(255.f * (1.f - f) + 0.5f);
  switch (i) {
    case 0: return Rgb{255, up, 0};
    case 1: return Rgb{down, 255, 0};
    case 2: return Rgb{0, 255, up};
    case 3: return Rgb{0, down, 255};
    case 4: return Rgb{up, 0, 255};
    default: return Rgb{255, 0, down};
  }
}

// Shift light colours for LED i of n: the first 60 % green, the next 20 % yellow, the last 20 % red.
inline Rgb zoneColour(unsigned i, unsigned n) {
  const float at = (i + 0.5f) / float(n);
  return at < 0.6f ? Rgb{0, 255, 0} : at < 0.8f ? Rgb{255, 160, 0} : Rgb{255, 0, 0};
}

// Fills px[0..n) for time t (ms since the demo started) at full colour; the caller applies the
// brightness scale. Returns the step name.
inline const char* demo(uint32_t t, Rgb* px, unsigned n) {
  t %= demoLength();
  size_t s = 0;
  while (t >= kDemo[s].ms) { t -= kDemo[s].ms; ++s; }
  const Step step = kDemo[s].step;
  const float f = float(t) / float(kDemo[s].ms);
  for (unsigned i = 0; i < n; ++i) {
    Rgb c{};
    switch (step) {
      case Step::Chase: if (i == unsigned(f * n)) c = Rgb{255, 255, 255}; break;
      case Step::Red: c = Rgb{255, 0, 0}; break;
      case Step::Green: c = Rgb{0, 255, 0}; break;
      case Step::Blue: c = Rgb{0, 0, 255}; break;
      case Step::Sweep: if (float(i) < f * float(n) + 0.5f) c = zoneColour(i, n); break;
      case Step::Flash: if ((t / 63) % 2 == 0) c = Rgb{255, 0, 0}; break;
      case Step::Rainbow: c = wheel(float(i) / float(n) + f * 2.f); break;
      case Step::Gap: break;
    }
    px[i] = c;
  }
  return kDemo[s].name;
}

}  // namespace shiftlight
