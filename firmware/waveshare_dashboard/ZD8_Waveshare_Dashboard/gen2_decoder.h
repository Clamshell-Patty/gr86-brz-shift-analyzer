#pragma once
#include "capture_protocol.h"
#include <math.h>

// Candidate decoder shared by native and ESP32 simulation builds. Not enabled
// in deployed firmware. Sources/units/confidence: docs/can-signals.md.
namespace zd8 { namespace gen2 {
enum class Signal : uint8_t {
  Rpm, Neutral, AcceleratorPct, AcClutch, SteeringDeg, YawDegS,
  SpeedSourceUnits, BrakeSwitch, BrakePressureEstimateKpa, AlternateSpeedSourceUnits,
  LateralSourceUnits, LongitudinalSourceUnits, Reverse, ClutchPressed, Gear,
  OilC, CoolantC, AirC, FuelRaw, FuelPct, LeftBlink, RightBlink, IndicatorMode,
  DriverDoorOpen, PassengerDoorOpen, ParkingBrakeCandidate, HighBeamCandidate,
  ReverseDuplicate, BrakeDuplicate, DriverDoorDuplicate, PassengerDoorDuplicate,
  UnlockBitsCandidate, HighBeamDuplicate, FanOnCandidate, AcRequestCandidate, Count
};
enum class Status : uint8_t { Missing, Unavailable, Stale, Candidate };
struct Reading {
  double value = NAN;
  uint32_t age_ms = UINT32_MAX;
  Status status = Status::Missing;
};
struct Sample {
  double value = NAN;
  uint32_t received_ms = 0, initial_age_ms = 0;
  bool seen = false, available = false;
};
inline uint32_t freshness_ms(Signal id) {
  switch (id) {
    case Signal::OilC: case Signal::CoolantC: case Signal::AirC:
    case Signal::FuelRaw: case Signal::FuelPct: return 2000;
    case Signal::DriverDoorDuplicate: case Signal::PassengerDoorDuplicate:
    case Signal::UnlockBitsCandidate: case Signal::HighBeamDuplicate: return 3000;
    case Signal::Rpm: case Signal::Neutral: case Signal::AcceleratorPct:
    case Signal::SpeedSourceUnits: case Signal::BrakeSwitch:
    case Signal::BrakePressureEstimateKpa: case Signal::SteeringDeg:
    case Signal::YawDegS: case Signal::AlternateSpeedSourceUnits:
    case Signal::LateralSourceUnits: case Signal::LongitudinalSourceUnits: return 200;
    default: return 500;
  }
}
inline int32_t signed16(const uint8_t *b) {
  const uint32_t raw = uint32_t(b[0]) | (uint32_t(b[1]) << 8);
  return raw & 0x8000 ? int32_t(raw) - 65536 : int32_t(raw);
}
inline int32_t signed8(uint8_t b) { return b & 128 ? int32_t(b) - 256 : b; }

class State {
  Sample samples_[size_t(Signal::Count)]{};
public:
  uint32_t decoded = 0, ignored = 0, invalid = 0;
  Reading read(Signal id, uint32_t now) const {
    Reading r;
    if (size_t(id) >= size_t(Signal::Count)) return r;
    const auto &s = samples_[size_t(id)];
    if (!s.seen) return r;
    const uint32_t local_age = elapsed(now, s.received_ms);
    r.age_ms = local_age >= 0x80000000u || s.initial_age_ms > UINT32_MAX - local_age
        ? UINT32_MAX : s.initial_age_ms + local_age;
    r.status = r.age_ms > freshness_ms(id) ? Status::Stale
        : s.available ? Status::Candidate : Status::Unavailable;
    if (r.status == Status::Candidate) r.value = s.value;
    return r;
  }
  bool ingest(const Frame &f, uint32_t sender_now, uint32_t received_ms) {
    if (!valid_frame(f) || f.flags != 0 || f.dlc != 8) { ++invalid; return false; }
    const uint32_t age = source_age(sender_now, f.timestamp_ms, 0);
    if (age == UINT32_MAX) { ++invalid; return false; }
    const uint8_t *b = f.data;
    auto set = [&](Signal id, double v, bool available = true) {
      auto &s = samples_[size_t(id)];
      s.value = v; s.seen = true; s.available = available;
      s.received_ms = received_ms; s.initial_age_ms = age;
    };
    switch (f.id) {
      case 0x040:
        set(Signal::Rpm, (uint32_t(b[2]) | (uint32_t(b[3]) << 8)) & 0x3fff);
        set(Signal::Neutral, (b[3] & 128) != 0);
        set(Signal::AcceleratorPct, b[4] / 2.55); break;
      case 0x041: set(Signal::AcClutch, (b[7] & 2) != 0); break;
      case 0x138:
        set(Signal::SteeringDeg, signed16(b + 2) * -0.1);
        set(Signal::YawDegS, signed16(b + 4) * -0.2725); break;
      case 0x139:
        set(Signal::SpeedSourceUnits, ((uint32_t(b[2]) | (uint32_t(b[3]) << 8)) & 8191) * 0.015694);
        set(Signal::BrakeSwitch, (b[4] & 4) != 0);
        set(Signal::BrakePressureEstimateKpa, uint32_t(b[5]) * 128); break;
      case 0x143:
        set(Signal::AlternateSpeedSourceUnits, ((uint32_t(b[3]) | (uint32_t(b[4]) << 8)) & 16383) * 0.015694); break;
      case 0x13b:
        set(Signal::LateralSourceUnits, signed8(b[6]) * 0.2);
        set(Signal::LongitudinalSourceUnits, signed8(b[7]) * -0.1); break;
      case 0x228: set(Signal::Reverse, (b[2] & 1) != 0); break;
      case 0x241: {
        set(Signal::ClutchPressed, (b[5] & 128) != 0);
        const uint8_t gear = (b[4] >> 3) & 7;
        // Trial 2: zero is not proof of neutral. Keep neutral/reverse separate.
        set(Signal::Gear, gear, gear >= 1 && gear <= 6); break;
      }
      case 0x345: set(Signal::OilC, int(b[3]) - 40); set(Signal::CoolantC, int(b[4]) - 40); break;
      case 0x390:
        set(Signal::AirC, b[4] / 2.0 - 40);
        set(Signal::LeftBlink, (b[6] & 4) != 0); set(Signal::RightBlink, (b[6] & 8) != 0); break;
      case 0x393: {
        const uint32_t fuel = (uint32_t(b[4]) | (uint32_t(b[5]) << 8)) & 1023;
        set(Signal::FuelRaw, fuel);
        // Conservative simulation policy, NOT an established ECU sentinel map.
        // Suppresses trial-2 startup 1022 and boundary 1023; may hide near-empty fuel.
        set(Signal::FuelPct, 100 - fuel / 10.23, fuel < 1022); break;
      }
      case 0x3ae: {
        const uint8_t mode = (b[3] >> 4) & 7;
        set(Signal::IndicatorMode, mode, mode == 0 || mode == 1 || mode == 3 || mode == 5); break;
      }
      case 0x3ac:
        set(Signal::DriverDoorOpen, (b[4] & 1) != 0); set(Signal::PassengerDoorOpen, (b[4] & 2) != 0);
        set(Signal::ParkingBrakeCandidate, (b[6] & 32) != 0); set(Signal::HighBeamCandidate, (b[7] & 4) != 0);
        set(Signal::ReverseDuplicate, (b[6] & 16) != 0); set(Signal::BrakeDuplicate, (b[6] & 64) != 0); break;
      case 0x652:
        set(Signal::DriverDoorDuplicate, (b[3] & 1) != 0); set(Signal::PassengerDoorDuplicate, (b[3] & 2) != 0);
        set(Signal::UnlockBitsCandidate, b[2] & 3); break;
      case 0x651: set(Signal::HighBeamDuplicate, (b[3] & 1) != 0); break;
      case 0x2d2:
        set(Signal::FanOnCandidate, (b[4] & 32) != 0); set(Signal::AcRequestCandidate, (b[2] & 8) != 0); break;
      default: ++ignored; return false;
    }
    ++decoded; return true;
  }
};

// Software receiver seam: same wire codec as the real S3, without radio/UI APIs.
struct Receiver {
  State state;
  SequenceTracker tracking;
  uint32_t malformed = 0;
  bool accept(const uint8_t *wire, size_t length, uint32_t received_ms) {
    Packet packet{};
    if (!decode(wire, length, packet)) { ++malformed; return false; }
    const bool new_session = !tracking.seen || tracking.session != packet.session;
    if (!tracking.accept(packet.session, packet.sequence)) return false;
    if (new_session) state = State{};
    if ((packet.flags & (kCanReady | kSourceSeen)) != (kCanReady | kSourceSeen)) {
      state = State{}; return true;
    }
    for (unsigned i = 0; i < packet.count; ++i)
      state.ingest(packet.frames[i], packet.uptime_ms, received_ms);
    return true;
  }
};
} }
