#pragma once
// ZD8 LILYGO v0.5.22 demo drive (LAB/bench only, never sent anywhere): the anime gauge mock-up's
// scripted drive as time-stamped decoded samples into raijin::Model, the same entry point as the
// RAIJIN playback. Everything downstream is the real code: the shift scorer grades the shifts
// (each shift is built with a set rev-match gap, so the ranks come out as written below), the
// pages draw from the model and the shift light strip follows its RPM and oil temperature.
// Samples every 10 ms (0x040 RPM and pedal, 0x241 gear and clutch), 20 ms (0x139 speed and
// brake) and 100 ms (0x345 oil and coolant). Fuel and intake air are not in the model; the
// display takes them from fuelL() and airC() while the demo runs.
//
// Chapters (BUTTON_1 jumps to the next): 0 cold start, 1 warm upshifts, 2 downshifts,
// 3 link lost, 4 low fuel, 5 park and fall asleep. The drive loops.

#include "raijin_model.h"
#include <cmath>
#include <cstdint>

namespace anime {
class DemoDrive {
public:
  enum Kind : uint8_t { Set, Hold, Ramp, Launch, Up, Down, Corner, HardBrake, LinkOff, Stop };
  struct Step { Kind kind; uint8_t chapter; int16_t dur; int16_t a, b; };
  // Set: a = gear (0 neutral), b = rpm; oil, coolant, air and fuel from kSet below.
  // Ramp: a = target rpm. Up/Down: a = new gear, b = rev-match gap in rpm (scorer rank in the comment).
  // Corner: a = peak lateral g * 100. HardBrake: a = peak longitudinal g * 100.
  static constexpr unsigned kChapters = 6;

private:
  static const Step* steps(unsigned& n) {
    static const Step s[] = {
      {Set, 0, 0, 0, 900}, {Hold, 0, 5000, 0, 0}, {Launch, 0, 1000, 0, 0}, {Ramp, 0, 2500, 4700, 0},
      {Up, 0, 700, 2, 400},                   // 1 -> 2, GREAT
      {Hold, 0, 1500, 0, 0},
      {Set, 1, 0, 2, 3400}, {Ramp, 1, 3000, 7150, 0}, {Up, 1, 700, 3, 40},   // 2 -> 3, PERFECT
      {Hold, 1, 1200, 0, 0}, {Ramp, 1, 2400, 6100, 0}, {Up, 1, 700, 4, 800},  // 3 -> 4, GOOD
      {Ramp, 1, 1800, 3800, 0},
      {Corner, 1, 1600, 55, 0}, {Corner, 1, 1800, -78, 0},                   // S-curve: worried -> overload
      {HardBrake, 1, 1200, -82, 0},                                          // hard braking (>0.4g): ouch
      {Set, 2, 0, 4, 2800}, {Hold, 2, 600, 0, 0}, {Down, 2, 1400, 3, 30},    // 4 -> 3, PERFECT heel-and-toe (Paper Mario spin)
      {Hold, 2, 2600, 0, 0}, {Down, 2, 1400, 2, -1800},                      // 3 -> 2, MISS (shake + gloom)
      {Hold, 2, 3000, 0, 0},
      {Set, 3, 0, 4, 2600}, {Hold, 3, 600, 0, 0}, {LinkOff, 3, 4500, 0, 0}, {Hold, 3, 1500, 0, 0},
      {Set, 4, 0, 4, 2600}, {Hold, 4, 4500, 0, 0},
      {Set, 5, 0, 3, 2400}, {Hold, 5, 600, 0, 0}, {Stop, 5, 2500, 0, 0}, {Hold, 5, 13000, 0, 0},
    };
    n = sizeof(s) / sizeof(s[0]);
    return s;
  }
  struct Env { double oil, cool, air, fuel; };
  static Env setEnv(unsigned chapter) {
    if (chapter == 0) return {38, 52, 14, 38};
    if (chapter == 4) return {88, 86, 24, 6};
    return {88, 86, 24, 38};
  }
  // drive state
  unsigned step = 0; int at = 0; raijin::Time pos = 0;
  double rpm = 900, speed = 0, pedal = 0, kpa = 0, from = 0, entry = 0, tgt = 0, gLat = 0, gLong = 0;
  int gear = 0, canGear = 0, clutch = 0, origin = 0; bool link = true;
  Env env{38, 52, 14, 38};
  double speedFor(double r, int g) const { const double per = raijin::target(1.0, g); return g >= 1 && g <= 6 && per > 0 ? r / per : 0; }

  void begin(const Step& s) {
    at = 0; entry = rpm;
    switch (s.kind) {
      case Set:
        env = setEnv(s.chapter); gear = canGear = s.a; rpm = s.b; clutch = 0; pedal = 0; kpa = 0; link = true;
        gLat = 0; gLong = 0; speed = gear ? speedFor(rpm, gear) : 0; break;
      case Up: case Down: origin = gear; tgt = raijin::target(speed, s.a) + s.b; break;
      default: break;
    }
  }
  // One 10 ms step of the current script step; t = ms into it.
  void advance(const Step& s, int t) {
    const double k = s.dur > 0 ? double(t) / s.dur : 1.0;
    const double prevSpeed = speed;
    gLat = 0;
    switch (s.kind) {
      case Set: break;
      case Hold:
        rpm += std::sin(double(pos) * 0.013) * 1.5;
        if (gear && !clutch) speed = speedFor(rpm, gear);
        pedal = speed > 1.0 ? 0.18 : 0.0; kpa = 0; gLong = 0; break;
      case Ramp:
        rpm = entry + (s.a - entry) * k; pedal = s.a > entry ? 0.85 : 0.03; kpa = 0;
        if (gear) speed = speedFor(rpm, gear);
        gLong = std::fmax(-1.1, std::fmin(0.8, ((speed - prevSpeed) / 3.6) / 0.01 / 9.80665)); break;
      case Launch:   // from standstill in first: clutch slips up to 1600 rpm, released at 800 ms
        gear = canGear = 1; pedal = 0.3; kpa = 0;
        if (t < 800) { clutch = 1; rpm = 900 + 700 * k; speed = speedFor(1600, 1) * t / 800.0; }
        else { clutch = 0; rpm = 1600; speed = speedFor(rpm, 1); }
        gLong = std::fmax(-1.1, std::fmin(0.8, ((speed - prevSpeed) / 3.6) / 0.01 / 9.80665)); break;
      case Up: {
        const int to = s.a; const double land = raijin::target(speed, to);
        pedal = t < 600 ? 0.0 : 0.3; kpa = 0; gLong = 0;
        canGear = t < 150 ? origin : (t < 300 ? 0 : to);
        if (t < 450) { clutch = 1; rpm = tgt + (entry - tgt) * std::exp(-t / 120.0); }
        else { clutch = 0; gear = to; rpm = land + (tgt - land) * std::exp(-(t - 450) / 40.0); }
        break;
      }
      case Down: {
        const int to = s.a; const double land = raijin::target(speed, to);
        const double w = std::sin(k * 3.14159265);
        kpa = 2500; canGear = t < 200 ? origin : (t < 500 ? 0 : to);
        gLong = -0.68 * w; gLat = (s.b > -500) ? (0.38 * w) : 0.0;
        if (t < 1000) {
          clutch = 1;
          if (t < 250) { pedal = 0; rpm = 1000 + (entry - 1000) * std::exp(-t / 150.0); from = rpm; }
          else if (t < 650) { pedal = 0.6; rpm = from + (tgt - from) * (t - 250) / 400.0; }
          else { pedal = 0; rpm = tgt; }
        } else { clutch = 0; gear = to; pedal = 0; rpm = land + (tgt - land) * std::exp(-(t - 1000) / 40.0); }
        break;
      }
      case Corner:
        gLat = std::sin(k * 3.14159265) * (double(s.a) / 100.0);
        gLong = 0; pedal = 0.22; kpa = 0; break;
      case HardBrake:
        gLong = std::sin(k * 3.14159265) * (double(s.a) / 100.0);
        pedal = 0; kpa = 4500 * std::sin(k * 3.14159265);
        if (gear && !clutch) { rpm = std::fmax(1800.0, entry - 900.0 * k); speed = speedFor(rpm, gear); }
        break;
      case LinkOff: link = false; gLong = 0; break;
      case Stop:   // clutch in, neutral, brake to a stop, idle
        clutch = t < s.dur - 200 ? 1 : 0; gear = canGear = 0; pedal = 0; kpa = 3000 * (1 - k);
        speed = std::fmax(0.0, (1 - k) * speedFor(entry, 3)); rpm = 880 + (entry - 880) * std::exp(-t / 300.0);
        gLong = -0.35 * (1 - k); break;
    }
  }
  void emit(raijin::Model& model) {
    if (!link) return;
    const raijin::Time t = pos;
    model.packet(t);
    const int neutral = canGear == 0 && !clutch ? 1 : 0;
    model.sample(t, {0x040, int(std::lround(rpm)), int(std::lround(pedal * 255)), neutral});
    model.sample(t, {0x241, canGear, clutch, 0});
    if (pos % 20 == 0) model.sample(t, {0x139, int(std::lround(speed / 0.0564984)), int(std::lround(kpa / 128)), 0});
    if (pos % 100 == 0) model.sample(t, {0x345, int(std::lround(env.oil + 40)), int(std::lround(env.cool + 40)), 0});
  }

public:
  unsigned chapter() const { unsigned n; return steps(n)[step].chapter; }
  double fuelL() const { return env.fuel; }
  double airC() const { return env.air; }
  double latG() const { return gLat; }
  double longG() const { return gLong; }
  raijin::Time elapsedMs() const { return pos; }
  void start(raijin::Model& model, unsigned chapterIndex = 0) {
    unsigned n; const Step* s = steps(n);
    step = 0;
    for (unsigned i = 0; i < n; ++i) if (s[i].chapter == chapterIndex % kChapters) { step = i; break; }
    pos = 0; model.resetLink(); model.tick(0);
    begin(s[step]);
  }
  // 50 ms of drive, then the model frame, like raijin::Playback::tick.
  void tick(raijin::Model& model) {
    unsigned n; const Step* s = steps(n);
    for (int i = 0; i < 5; ++i) {
      pos += 10;
      while (at >= s[step].dur) {
        step = (step + 1) % n;
        begin(s[step]);
        if (s[step].dur > 0) break;
      }
      advance(s[step], at);
      at += 10;
      emit(model);
    }
    model.tick(pos);
  }
};
}  // namespace anime
