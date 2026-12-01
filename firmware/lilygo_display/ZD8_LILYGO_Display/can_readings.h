#pragma once
#include "capture_protocol.h"

namespace zd8 {
// Latest frame per identifier and frame type. The phone reads a snapshot of
// this table, while the display continues accepting packets at capture rate.
struct CanReadings {
  static constexpr unsigned capacity = 128;
  struct Entry {
    int64_t sampleAt;
    uint32_t id;
    uint8_t flags, dlc, data[8];
  };
  Entry entries[capacity]{};
  unsigned count = 0;
  uint32_t omitted = 0;
  float wheelKmh[4]{};
  bool wheelsValid = false;
  int64_t wheelAt = 0;

  void reset() { count=0; omitted=0; wheelsValid=false; windowSize=0; wheelHead=0; }

  void observe(const Frame& f, int64_t sampleAt) {
    if (!valid_frame(f)) return;
    unsigned i=0;
    while (i<count && (entries[i].id!=f.id || entries[i].flags!=f.flags)) ++i;
    if (i==count) {
      if (count==capacity) { if (omitted<UINT32_MAX) ++omitted; return; }
      ++count;
    } else if (sampleAt<entries[i].sampleAt) return;
    Entry& e=entries[i];
    e.sampleAt=sampleAt; e.id=f.id; e.flags=f.flags; e.dlc=f.dlc;
    memcpy(e.data,f.data,sizeof(e.data));
    if (f.id==0x13c && !f.flags) { updateWheels(f); wheelAt=sampleAt; }
  }

  // Only the HTTP-facing portion is copied to the server task.
  void copyLatest(const CanReadings& source) {
    count=source.count; omitted=source.omitted; wheelsValid=source.wheelsValid; wheelAt=source.wheelAt;
    memcpy(entries,source.entries,count*sizeof(Entry));
    memcpy(wheelKmh,source.wheelKmh,sizeof(wheelKmh));
  }

  static uint32_t age(int64_t now, int64_t sampled) {
    if (now<=sampled) return 0;
    const auto elapsed=static_cast<uint64_t>(now-sampled);
    return elapsed>UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(elapsed);
  }

private:
  struct WheelSample { uint32_t stamp; uint8_t counts[4]; };
  static constexpr unsigned window = 11;
  WheelSample wheelWindow[window]{};
  unsigned wheelHead=0, windowSize=0;

  // The two-drive ASC study used ten adjacent 15–25 ms source intervals.
  // Browser polling would discard the samples needed to unwrap these counters.
  void updateWheels(const Frame& f) {
    wheelsValid=false;
    if (f.dlc!=8 || f.data[2]>=96 || f.data[3]>=96 || f.data[4]>=96 || f.data[5]>=96) {
      windowSize=0; return;
    }
    if (windowSize) {
      const auto& prev=wheelWindow[(wheelHead+window-1)%window];
      const uint32_t dt=f.timestamp_ms-prev.stamp;
      if (dt<15 || dt>25) windowSize=0;
    }
    auto& last=wheelWindow[wheelHead];
    last.stamp=f.timestamp_ms;
    memcpy(last.counts,f.data+2,4);
    wheelHead=(wheelHead+1)%window;
    if (windowSize<window) ++windowSize;
    if (windowSize!=window) return;
    unsigned increments[4]{};
    for (unsigned j=1;j<window;++j) {
      const auto& a=wheelWindow[(wheelHead+j-1)%window];
      const auto& b=wheelWindow[(wheelHead+j)%window];
      for (unsigned w=0;w<4;++w)
        increments[w]+=(96u+b.counts[w]-a.counts[w])%96;
    }
    const uint32_t ms=f.timestamp_ms-wheelWindow[wheelHead].stamp;
    for (unsigned w=0;w<4;++w) wheelKmh[w]=increments[w]*0.0201545f*3600.0f/ms;
    wheelsValid=true;
  }
};
} // namespace zd8
