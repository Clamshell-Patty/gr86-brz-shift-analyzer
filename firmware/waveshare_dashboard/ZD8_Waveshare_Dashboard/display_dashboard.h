#pragma once
#include "gen2_decoder.h"
#include <stdio.h>

namespace zd8 { namespace dashboard {
// Preliminary 320x170 LCD policy, not a requirement for future displays.
constexpr uint32_t kDrawIntervalMs = 50;
constexpr uint16_t kBlack = 0x0000, kWhite = 0xffff, kGrey = 0xad55;
constexpr uint16_t kCyan = 0x07ff, kAmber = 0xfd20, kRed = 0xf800, kLine = 0x3186;
enum class Link : uint8_t { Live, Waiting, Unpaired, RadioError, LinkLost, CanError, NoCan, CanStale };
inline const char *link_text(Link link) {
  switch (link) {
    case Link::Live: return "LIVE";
    case Link::Waiting: return "WAIT LINK";
    case Link::Unpaired: return "UNPAIRED";
    case Link::RadioError: return "RADIO ERROR";
    case Link::LinkLost: return "LINK LOST";
    case Link::CanError: return "CAN ERROR";
    case Link::NoCan: return "NO CAN DATA";
    default: return "CAN STALE";
  }
}
struct Telemetry {
  gen2::State signals;
  SequenceTracker tracking;
  Packet latest{};
  uint32_t last_rx = 0, packets = 0, frames = 0;
  bool seen = false;
  bool accept(const Packet &p, uint32_t received_ms) {
    const bool reset = !seen || p.session != tracking.session;
    if (!tracking.accept(p.session, p.sequence)) return false;
    if (reset) signals = gen2::State{};
    seen = true; latest = p; last_rx = received_ms; ++packets; frames += p.count;
    if ((p.flags & (kCanReady | kSourceSeen)) != (kCanReady | kSourceSeen)) {
      signals = gen2::State{}; return true;
    }
    for (unsigned i = 0; i < p.count; ++i) signals.ingest(p.frames[i], p.uptime_ms, received_ms);
    return true;
  }
  Link link(uint32_t now, bool paired, bool radio_ready) const {
    if (!paired) return Link::Unpaired;
    if (!radio_ready) return Link::RadioError;
    if (!seen) return Link::Waiting;
    if (elapsed(now, last_rx) > 3000) return Link::LinkLost;
    if (!(latest.flags & kCanReady) || latest.health[DriverState] != 1) return Link::CanError;
    if (!(latest.flags & kSourceSeen)) return Link::NoCan;
    if (source_age(latest.uptime_ms, latest.health[LastSourceMs], elapsed(now, last_rx)) > 2000)
      return Link::CanStale;
    return Link::Live;
  }
  bool source_faults() const {
    return latest.health[Rejected] || latest.health[DriverMissed] || latest.health[DriverOverrun] ||
        latest.health[BusErrors] || latest.health[CaptureDrops] || latest.health[SendEnqueueFailures] ||
        latest.health[SendCallbackFailures] || tracking.gaps;
  }
};
struct View {
  char speed[5] = "---", rpm[6] = "----", oil[5] = "--", coolant[5] = "--";
  char air[5] = "--", pedal[5] = "--", gear[3] = "";
  const char *banner = "WAIT LINK";
  uint16_t banner_color = kAmber;
};
inline bool number(char *out, size_t size, const gen2::Reading &r, double scale,
                   double low, double high) {
  const double value = r.value * scale;
  if (r.status != gen2::Status::Candidate || !isfinite(value) || value < low || value > high) return false;
  snprintf(out, size, "%ld", long(lround(value))); return true;
}
inline View make_view(const Telemetry &t, uint32_t now, bool paired, bool radio_ready, bool rx_fault) {
  using gen2::Signal;
  View v;
  const Link link = t.link(now, paired, radio_ready);
  v.banner = link_text(link);
  if (link != Link::Live) {
    if (link == Link::RadioError || link == Link::CanError || link == Link::LinkLost) v.banner_color = kRed;
    return v; // Hard link/CAN failure blanks even recently cached values.
  }
  // Upstream FakeToyotaGR86 encodes 10 m/s as raw 637 (~36 km/h).
  // Conversion is a source-backed hypothesis; compare against car/GPS before relying on it.
  const bool speed = number(v.speed, sizeof(v.speed), t.signals.read(Signal::SpeedSourceUnits, now), 3.6, 0, 999);
  const bool rpm = number(v.rpm, sizeof(v.rpm), t.signals.read(Signal::Rpm, now), 1, 0, 9999);
  number(v.oil, sizeof(v.oil), t.signals.read(Signal::OilC, now), 1, -40, 215);
  number(v.coolant, sizeof(v.coolant), t.signals.read(Signal::CoolantC, now), 1, -40, 215);
  number(v.air, sizeof(v.air), t.signals.read(Signal::AirC, now), 1, -40, 100);
  number(v.pedal, sizeof(v.pedal), t.signals.read(Signal::AcceleratorPct, now), 1, 0, 100.0001);
  const auto reverse = t.signals.read(Signal::Reverse, now);
  const auto neutral = t.signals.read(Signal::Neutral, now);
  if (reverse.status == gen2::Status::Candidate && reverse.value == 1) memcpy(v.gear, "R", 2);
  else if (!(neutral.status == gen2::Status::Candidate && neutral.value == 1)) number(v.gear, sizeof(v.gear), t.signals.read(Signal::Gear, now), 1, 1, 6);
  if (!speed || !rpm) v.banner = "WAIT DATA";
  else if (rx_fault || t.source_faults()) v.banner = "DATA LOSS";
  else v.banner_color = kCyan;
  return v;
}

// Same drawing commands run on the LCD sprite and the host bitmap preview.
template<class Canvas> void render(Canvas &c, const View &v) {
  c.fillScreen(kBlack);
  c.fillRect(0, 0, 320, 19, kLine);
  c.setTextColor(kAmber, kLine); c.drawString("PRELIM", 5, 1, 2);
  char gear[8]; snprintf(gear, sizeof(gear), "G:%s", v.gear);
  c.setTextColor(kWhite, kLine); c.drawCentreString(gear, 132, 1, 2);
  c.setTextColor(v.banner_color, kLine); c.drawCentreString(v.banner, 251, 1, 2);
  c.setTextColor(kGrey, kBlack);
  c.drawCentreString("SPEED km/h", 80, 23, 2);
  c.drawCentreString("ENGINE RPM", 240, 23, 2);
  c.setTextColor(kWhite, kBlack);
  c.drawCentreString(v.speed, 80, 46, 7);
  c.drawCentreString(v.rpm, 240, 46, 7);
  c.fillRect(159, 25, 1, 74, kLine);
  c.fillRect(0, 109, 320, 1, kLine);
  const char *labels[] = {"OIL C", "COOL C", "AIR C", "PEDAL %"};
  const char *values[] = {v.oil, v.coolant, v.air, v.pedal};
  for (unsigned i = 0; i < 4; ++i) {
    const int x = 40 + int(i) * 80;
    c.setTextColor(kGrey, kBlack); c.drawCentreString(labels[i], x, 115, 2);
    c.setTextColor(kCyan, kBlack); c.drawCentreString(values[i], x, 137, 4);
    if (i) c.fillRect(int(i) * 80, 116, 1, 49, kLine);
  }
}
} }
