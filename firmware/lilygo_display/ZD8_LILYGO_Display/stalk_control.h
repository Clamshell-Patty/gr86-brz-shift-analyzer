#pragma once
// Cruise stalk as a display controller when cruise main is off.
// Receive-only: reads two broadcasts the gateway already relays; nothing is sent to the car.
// Signal (docs/can-signals.md):
//   0x146 byte 5, rest 0x01: up 0x10, down 0x08, pull 0x20, side button 0x04 while held.
// Up and down count when pressed; a pull counts only once it has been held for 2 s
// (PullHold, once per pull), so a short pull does nothing.
//   0x241 byte 6 mask 0x40 toggled with each side-button press: taken as cruise main ON (not yet checked
//   against the cluster lamp). Presses count only while a fresh 0x241 frame says cruise main is off, so the
//   stalk never steers the display while it can also set or resume cruise.
#include <cstdint>
#include "capture_protocol.h"

namespace stalk {
enum class Press : uint8_t { None, Up, Down, PullHold };

constexpr uint32_t kStalkId = 0x146, kCruiseId = 0x241;
constexpr uint8_t kUp = 0x10, kDown = 0x08, kPull = 0x20, kSide = 0x04;
constexpr uint8_t kCruiseMain = 0x40;
constexpr int64_t kCruiseFreshMs = 500;   // 0x241 arrives at about 20 Hz
constexpr unsigned kReleaseFrames = 2;    // clear stalk frames needed before the next press (about 40 ms)
constexpr int64_t kHoldMs = 2000;         // pull held this long (stalk frame times) to count

class Control {
  int64_t cruiseAt = INT64_MIN, stalkAt = INT64_MIN;
  bool cruiseOn = true;                    // unknown counts as on: no presses until 0x241 is seen
  bool armed = false;                      // a press needs a seen release first, so a held stalk at start is ignored
  bool holding = false;                    // a pull is being held and has not counted yet
  int64_t pullAt = 0;
  unsigned clear = 0;
  Press queue[4]{};
  unsigned head = 0, count = 0;
  static bool standard8(const zd8::Frame& f) { return !f.flags && f.dlc == 8; }
  void push(Press p) {
    if (count == 4) { head = (head + 1) % 4; --count; }   // keep the newest four
    queue[(head + count++) % 4] = p;
  }
  bool cruiseOff(int64_t at) const {
    return cruiseAt != INT64_MIN && at - cruiseAt <= kCruiseFreshMs && cruiseAt - at <= kCruiseFreshMs && !cruiseOn;
  }
  void record(Press p, int64_t at) {
    if (!cruiseOff(at)) { ++blocked; return; }
    ++presses;
    push(p);
  }
public:
  uint32_t presses = 0, blocked = 0;       // counters for the USB report
  void reset() { *this = Control{}; }
  // sampleAt: the frame's time on one clock (ms). Frames older than the last stalk frame are ignored.
  void observe(const zd8::Frame& f, int64_t sampleAt) {
    if (!standard8(f)) return;
    if (f.id == kCruiseId) {
      if (sampleAt >= cruiseAt) { cruiseAt = sampleAt; cruiseOn = (f.data[6] & kCruiseMain) != 0; }
      return;
    }
    if (f.id != kStalkId || sampleAt < stalkAt) return;
    stalkAt = sampleAt;
    const uint8_t bits = f.data[5] & (kUp | kDown | kPull | kSide);
    if (!bits) {
      holding = false;
      if (clear < kReleaseFrames) ++clear;
      if (clear >= kReleaseFrames) armed = true;
      return;
    }
    clear = 0;
    if (armed) {                      // a new push begins
      armed = false;
      holding = false;
      if (bits == kUp || bits == kDown) record(bits == kUp ? Press::Up : Press::Down, sampleAt);
      else if (bits == kPull) { holding = true; pullAt = sampleAt; }
      return;                         // side button or two directions: nothing until released
    }
    if (!holding) return;
    if (bits != kPull) { holding = false; return; }   // changed during the hold: cancelled
    if (sampleAt - pullAt >= kHoldMs) { holding = false; record(Press::PullHold, sampleAt); }
  }
  bool take(Press& out) {
    if (!count) return false;
    out = queue[head]; head = (head + 1) % 4; --count;
    return true;
  }
};
} // namespace stalk
