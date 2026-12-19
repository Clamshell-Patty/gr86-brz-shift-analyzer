#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include "can_readings.h"
#include "fuel_model.h"
#include "gen2_decoder.h"
#include "raijin_model.h"

namespace lilygo {
// the Raijin slot (slug "raijin") shows Alcy2, the anime gauge, in place of the Alcy1 game.
enum class Page { Overview, Gear, Raijin, Tach };
enum class Source { Gateway, Usb, Demo };
// Live drives the strip from the car data with the saved LED settings (the start mode), Show runs
// the function demo. Demo is the v0.5.4 bench test (shiftlight::demo); its name stays "demo" for older pages.
enum class Leds { Off, Demo, Live, Show };
struct Controls {
  Page page = Page::Raijin;     // v0.5.22: Alcy2 is the start page
  uint8_t brightness = 12;
  bool knob = true;         // v0.5.4: the GPIO1 knob sets screen and LED brightness (off: the phone slider does);
                            // on by default, the phone slider is a saved manual override
  Leds leds = Leds::Live;   // v0.5.4: shift light bench strip, off or looping demo; live by default
};
// v0.5.4 shift light bench readings, measured by the display loop.
struct Shift {
  int32_t mv = -1;          // smoothed knob voltage in mV, -1 before the first sample
  float x = NAN;            // knob position 0..1 after calibration, NAN before the first sample
  uint8_t lcd = 0;          // backlight step the knob would set
  float led = 0.f;          // LED colour scale in use, 0..0.25
  const char* step = "off"; // demo step on the LEDs
};
struct Status {
  Controls controls;
  Source source = Source::Gateway;
  raijin::View view;
  zd8::gen2::Reading fuelPercent;
  zd8::fuel::View fuel;
  Shift shift;
};

// the knob position the phone slider stands for while it overrides the knob (1 = LEDs off, 16 = full).
inline float sliderX(uint8_t brightness) {
  const unsigned b = brightness < 1 ? 1u : brightness > 16 ? 16u : brightness;
  return float(b - 1) / 15.f;
}

inline const char* sourceName(Source source) {
  switch (source) {
    case Source::Usb: return "usb";
    case Source::Demo: return "demo";
    default: return "gateway";
  }
}

// cruise stalk: up steps back, down steps on, in the order Overview, Gear, Raijin (Alcy2), Tach, wrapping.
inline Page stepPage(Page page, int step) {
  const int n = 4, i = (int(page) + (step % n) + n) % n;
  return Page(i);
}

inline const char* pageName(Page page) {
  switch (page) {
    case Page::Gear: return "gear";
    case Page::Raijin: return "raijin";
    case Page::Tach: return "tach";
    default: return "overview";
  }
}

inline const char* ledsName(Leds leds) {
  switch (leds) {
    case Leds::Demo: return "demo";
    case Leds::Live: return "live";
    case Leds::Show: return "show";
    default: return "off";
  }
}

inline const char* linkName(raijin::Link link) {
  switch (link) {
    case raijin::Link::Live: return "live";
    case raijin::Link::Loss: return "loss";
    case raijin::Link::Stale: return "stale";
    case raijin::Link::Lost: return "lost";
    default: return "waiting";
  }
}

constexpr size_t kStateJsonSize = 512;   // v0.5.4: knob and LED fields
inline const char* integerOrNull(double value, char (&number)[16]) {
  if (!std::isfinite(value)) return "null";
  std::snprintf(number,sizeof(number),"%ld",std::lround(value));
  return number;
}
inline void stateJson(const Status& state, char (&json)[kStateJsonSize]) {
  const auto& v=state.view;
  char rpm[16], speed[16], pedal[16], brake[16], oil[16], coolant[16];
  char litres[16]="null", fuelAge[16]="null";
  if (state.fuel.remainingValid) {
    std::snprintf(litres,sizeof(litres),"%.1f",double(state.fuel.remainingL));
  } else if (std::isfinite(state.fuelPercent.value)) {
    // Same nominal 50 L tank estimate used by the Waveshare Overview.
    std::snprintf(litres,sizeof(litres),"%.1f",state.fuelPercent.value * 0.5);
  }
  if (state.fuelPercent.age_ms != UINT32_MAX) {
    std::snprintf(fuelAge,sizeof(fuelAge),"%lu",static_cast<unsigned long>(state.fuelPercent.age_ms));
  }
  const char gear[]={'"',v.gear,'"',0};
  const auto& k=state.shift;
  char knobMv[16]="null", knobPct[16]="null", knobLcd[16]="null";
  if (k.mv>=0) std::snprintf(knobMv,sizeof(knobMv),"%ld",static_cast<long>(k.mv));
  if (std::isfinite(k.x)) {
    std::snprintf(knobPct,sizeof(knobPct),"%ld",std::lround(k.x*100.f));
    std::snprintf(knobLcd,sizeof(knobLcd),"%u",unsigned(k.lcd));
  }
  const bool gearKnown=v.gear!='-' && !v.dim && v.link!=raijin::Link::Lost &&
      v.link!=raijin::Link::Wait && (v.can || v.gear=='R' || v.gear=='N' || std::isfinite(v.rpm));
  std::snprintf(json, sizeof(json),
      "{\"page\":\"%s\",\"brightness\":%u,\"source\":\"%s\",\"link\":\"%s\","
      "\"telemetry\":{\"rpm\":%s,\"speedKmh\":%s,\"gear\":%s,\"throttlePct\":%s,"
      "\"brakeKpa\":%s,\"clutch\":%s,\"oilC\":%s,\"coolantC\":%s,"
      "\"fuelLitres\":%s,\"fuelAgeMs\":%s},"
      "\"knob\":{\"on\":%s,\"mv\":%s,\"pct\":%s,\"lcd\":%s},\"leds\":{\"mode\":\"%s\",\"step\":\"%s\",\"scalePct\":%.1f}}",
      pageName(state.controls.page), unsigned(state.controls.brightness),
      sourceName(state.source), linkName(v.link), integerOrNull(v.rpm,rpm),
      integerOrNull(v.speed,speed), gearKnown?gear:"null", integerOrNull(v.pedal,pedal),
      integerOrNull(v.kpa,brake), v.clutch<0?"null":v.clutch?"true":"false",
      integerOrNull(v.oil,oil),integerOrNull(v.cool,coolant),litres,fuelAge,
      state.controls.knob?"true":"false",knobMv,knobPct,knobLcd,
      ledsName(state.controls.leds),state.shift.step,double(state.shift.led*100.f));
}

// Batch rows for Wi-Fi without allocating a whole JSON response on the ESP.
// The callback receives fragments in order and can abort on a closed socket.
template<class Send> bool readingsJson(const Status& state, const zd8::CanReadings& readings,
                                       int64_t viewAt, Send send) {
  char base[kStateJsonSize];
  stateJson(state,base);
  size_t length=std::strlen(base);
  if (!length || base[length-1]!='}' || !send(base,length-1)) return false;
  char chunk[512]=",\"frames\":[";
  length=std::strlen(chunk);
  auto flush=[&]() {
    const bool ok=send(chunk,length);
    length=0;
    return ok;
  };
  for (unsigned i=0;i<readings.count;++i) {
    const auto& e=readings.entries[i];
    if (sizeof(chunk)-length<64 && !flush()) return false;
    char hex[17]{};
    constexpr char digits[]="0123456789ABCDEF";
    if (!(e.flags&zd8::kRemote)) for (unsigned j=0;j<e.dlc;++j) {
      hex[j*2]=digits[e.data[j]>>4];
      hex[j*2+1]=digits[e.data[j]&15];
    }
    const int written=std::snprintf(chunk+length,sizeof(chunk)-length,
        "%s[%lu,%u,%u,%lu,\"%s\"]",i?",":"",static_cast<unsigned long>(e.id),
        unsigned(e.flags),unsigned(e.dlc),
        static_cast<unsigned long>(zd8::CanReadings::age(viewAt,e.sampleAt)),hex);
    if (written<0 || size_t(written)>=sizeof(chunk)-length) return false;
    length+=size_t(written);
  }
  if (!flush()) return false;
  char wheels[64]="null";
  if (readings.wheelsValid && zd8::CanReadings::age(viewAt,readings.wheelAt)<=200) {
    const auto& v=readings.wheelKmh;
    std::snprintf(wheels,sizeof(wheels),"[%.2f,%.2f,%.2f,%.2f]",v[0],v[1],v[2],v[3]);
  }
  const auto& fm=state.fuel;
  const int tail=std::snprintf(chunk,sizeof(chunk),
      "],\"omitted\":%lu,\"wheels\":%s,"
      "\"fuel\":{\"valid\":%s,\"flowLh\":%.2f,\"driveUsedL\":%.3f,\"tripUsedL\":%.3f,"
      "\"remainingL\":%.2f,\"remaining15CL\":%.2f,\"startupDriftL\":%.2f,"
      "\"slosh\":%s,\"toppedOff\":%s,\"saves\":%lu}}",
      static_cast<unsigned long>(readings.omitted),wheels,
      fm.remainingValid?"true":"false",double(fm.flowLhSmooth),double(fm.driveUsedL),
      double(fm.tripUsedL),double(fm.remainingL),double(fm.remaining15CL),
      double(fm.startupDriftTempCompL),fm.sloshAlert?"true":"false",
      fm.toppedOff?"true":"false",static_cast<unsigned long>(fm.saveCount));
  return tail>0 && size_t(tail)<sizeof(chunk) && send(chunk,size_t(tail));
}

// Alcy1 on the phone: the display's own scorer state, so the phone draws the same game
// the LCD shows. Ages are in ms at the moment of the reply (screen age + since).
constexpr size_t kGameJsonSize = kStateJsonSize + 1024;
inline const char* phaseName(raijin::Phase p) {
  switch (p) {
    case raijin::Phase::Armed: return "armed";
    case raijin::Phase::Seek: return "seek";
    case raijin::Phase::Pending: return "pending";
    default: return "idle";
  }
}
inline const char* tagName(raijin::Tag t) {
  switch (t) {
    case raijin::Tag::Held: return "held";
    case raijin::Tag::Can: return "can";
    case raijin::Tag::Disagree: return "disagree";
    default: return "";
  }
}
inline bool gameJson(const Status& state, const raijin::Screen& screen, int64_t since,
                     char (&json)[kGameJsonSize]) {
  char base[kStateJsonSize];
  stateJson(state,base);
  size_t n=std::strlen(base);
  if (!n || base[n-1]!='}') return false;
  std::memcpy(json,base,n-1);
  n-=1;
  auto add=[&](const char* fmt, auto... args) {
    if (n>=sizeof(json)) return false;
    const int w=std::snprintf(json+n,sizeof(json)-n,fmt,args...);
    if (w<0 || size_t(w)>=sizeof(json)-n) { n=sizeof(json); return false; }
    n+=size_t(w);
    return true;
  };
  const auto& v=screen.view;
  const auto& s=screen.session;
  char rpm[16], pedal[16], kpa[16], oil[16], cool[16], speed[24]="null";
  if (std::isfinite(v.speed)) std::snprintf(speed,sizeof(speed),"%.2f",v.speed);
  const char gear[]={v.gear,0};
  add(",\"game\":{\"phase\":\"%s\",\"tag\":\"%s\",\"gear\":\"%s\",\"dim\":%s,\"ref\":%d,\"can\":%d,"
      "\"rpm\":%s,\"speed\":%s,\"pedal\":%s,\"kpa\":%s,\"clutch\":%d,\"oil\":%s,\"cool\":%s,"
      "\"score\":%d,\"combo\":%d,\"best\":%d,\"shifts\":%d,\"syncSum\":%lu,\"total\":%lu,\"hist\":[",
      phaseName(v.phase),tagName(v.tag),v.gear=='"'||v.gear=='\\'?"-":gear,v.dim?"true":"false",v.ref,v.can,
      integerOrNull(v.rpm,rpm),speed,integerOrNull(v.pedal,pedal),integerOrNull(v.kpa,kpa),v.clutch,
      integerOrNull(v.oil,oil),integerOrNull(v.cool,cool),
      s.score,s.combo,s.best,s.shifts,static_cast<unsigned long>(s.syncSum),
      static_cast<unsigned long>(std::min<uint64_t>(s.total,UINT32_MAX)));
  // Oldest first, at most the eight chips the screen shows.
  const uint64_t first=s.total>8?s.total-8:0;
  for (uint64_t i=first;i<s.total;++i) {
    const auto& h=s.history[i%raijin::historySize];
    add("%s[%d,%d,%d,%d]",i==first?"":",",h.from,h.to,int(h.rank),h.sync);
  }
  const auto& u=screen.overlay;
  if (!u.active) add("%s","],\"overlay\":null}}");
  else {
    const auto& r=u.rec;
    char seal[24]="null";
    if (u.sealedAt!=raijin::missingTime)
      std::snprintf(seal,sizeof(seal),"%lld",static_cast<long long>(screen.now-u.sealedAt+since));
    add("],\"overlay\":{\"age\":%lld,\"left\":%lld,\"sealAge\":%s,\"rank\":%d,\"reason\":\"%s\","
        "\"from\":%d,\"to\":%d,\"sync\":%d,\"gap\":%ld,\"lock\":%ld,\"points\":%d,\"mult\":%d,\"sealed\":%s}}}",
        static_cast<long long>(screen.now-u.at+since),static_cast<long long>(u.until-screen.now-since),
        seal,int(r.rank),raijin::reasonName(r.reason),r.from,r.to,r.sync,
        std::isfinite(r.gap)?std::lround(r.gap):0L,std::isfinite(r.targetLock)?std::lround(r.targetLock):0L,
        r.points,r.mult,r.sealed?"true":"false");
  }
  return n<sizeof(json);
}

// One absolute setting per request. Retrying it produces the same result.
inline bool setControl(Controls& controls, const char* body) {
  if (!std::strncmp(body, "page=", 5)) {
    for (Page page : {Page::Overview, Page::Gear, Page::Raijin, Page::Tach}) {
      if (!std::strcmp(body + 5, pageName(page))) {
        controls.page = page;
        return true;
      }
    }
  } else if (!std::strncmp(body, "brightness=", 11)) {
    const char* digits = body + 11;
    if (*digits < '1' || *digits > '9') return false;
    unsigned level = unsigned(*digits++ - '0');
    if (*digits >= '0' && *digits <= '9') level = level * 10 + unsigned(*digits++ - '0');
    if (*digits || level > 16) return false;
    controls.brightness = uint8_t(level);
    controls.knob = false;   // moving the slider overrides the knob until knob=on
    return true;
  } else if (!std::strcmp(body, "knob=on") || !std::strcmp(body, "knob=off")) {
    controls.knob = body[6] == 'n';
    return true;
  } else if (!std::strncmp(body, "leds=", 5)) {
    for (Leds leds : {Leds::Off, Leds::Demo, Leds::Live, Leds::Show}) {
      if (!std::strcmp(body + 5, ledsName(leds))) {
        controls.leds = leds;
        return true;
      }
    }
  }
  return false;
}
} // namespace lilygo
