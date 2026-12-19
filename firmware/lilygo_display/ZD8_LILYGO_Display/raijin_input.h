#pragma once
#include "capture_protocol.h"
#include "can_readings.h"
#include "fuel_model.h"
#include "gen2_decoder.h"
#include "raijin_model.h"
#include "stalk_control.h"

namespace raijin {
inline bool decodeSample(const zd8::Frame& frame,Sample& out){
  if(frame.flags||frame.dlc!=8)return false;
  const uint8_t* b=frame.data;out={uint16_t(frame.id),0,0,0};
  const int w=b[2]|(int(b[3])<<8);
  switch(frame.id){
    case 0x040:out.a=w&0x3fff;out.b=b[4];out.c=(b[3]>>7)&1;break;
    case 0x139:out.a=w&0x1fff;out.b=b[5];out.c=(b[4]>>2)&1;break;
    case 0x241:out.a=(b[4]>>3)&7;out.b=b[5]>>7;break;
    case 0x228:out.a=b[2]&1;break;
    case 0x345:out.a=b[3];out.b=b[4];break;
    default:return false;
  }
  return true;
}
class Receiver {
  uint32_t previous=0;Time extended=0,offset=0;bool valid=false;
  zd8::gen2::State fuelDecoder;
  // turn signals for the shift light strip (candidates, docs/can-signals.md):
  // 0x390 byte 6 bit 2 (left) and bit 3 (right) pulse with the lamps; 0x3AE byte 3 bits 4-6 give the
  // mode (0 off, 1 left, 3 right, 5 hazards).
  Time leftAt=missingTime,rightAt=missingTime,modeAt=missingTime;int indicator=-1;
  // v0.5.25: ABS (0x139 B4.4), TC (0x139 B4.5), EyeSight BRAKE warning (0x322 B1.7)
  Time absAt=missingTime,tcAt=missingTime,brakeWarnAt=missingTime;
public:
  zd8::SequenceTracker sequence{};
  zd8::CanReadings readings;
  stalk::Control stalk;   // cruise stalk presses for the display (stalk_control.h)
  zd8::fuel::Model fuel;  // v0.5.25 slosh-rejected fuel model with thermal compensation
  void reset(){sequence={};previous=0;extended=offset=0;valid=false;fuelDecoder={};readings.reset();clearTurns();clearAlerts();stalk.reset();}
  void clearTurns(){leftAt=rightAt=modeAt=missingTime;indicator=-1;}
  void clearAlerts(){absAt=tcAt=brakeWarnAt=missingTime;}
  void beginFuel(const zd8::fuel::SavedState& saved,bool allowPersist=true){fuel.begin(saved,allowPersist);}
  const zd8::fuel::View& fuelView() const {return fuel.view();}
  bool consumeFuelSave(zd8::fuel::SavedState& out){return fuel.consumeSaveRequest(out);}
  bool absActive(Time now) const {return absAt!=missingTime&&now>=absAt&&now-absAt<=250;}
  bool tcActive(Time now) const {return tcAt!=missingTime&&now>=tcAt&&now-tcAt<=250;}
  bool eyesightBrake(Time now) const {return brakeWarnAt!=missingTime&&now>=brakeWarnAt&&now-brakeWarnAt<=350;}
  // A side is active while the mode (fresh within 1 s) names it, or for 800 ms after its lamp bit was last
  // set, so the LED holds through the lamp's off phase. Without car data both are off.
  struct Turns{bool left=false,right=false;};
  Turns turns(Time now) const {
    Turns t;
    const bool mode=modeAt!=missingTime&&now>=modeAt&&now-modeAt<=1000;
    auto recent=[now](Time at){return at!=missingTime&&now>=at&&now-at<=800;};
    t.left=(mode&&(indicator==1||indicator==5))||recent(leftAt);
    t.right=(mode&&(indicator==3||indicator==5))||recent(rightAt);
    return t;
  }
  zd8::gen2::Reading fuelPercent(Time now) const {
    return fuelDecoder.read(zd8::gen2::Signal::FuelPct,uint32_t(now));
  }
  // Overview: 0x390 air temperature (sensor location not established).
  zd8::gen2::Reading airC(Time now) const {
    return fuelDecoder.read(zd8::gen2::Signal::AirC,uint32_t(now));
  }
  // v0.5.22: 0x13B accelerometer candidates (m/s^2 -> g; positive left, positive forward).
  double latG(Time now) const {
    const auto r = fuelDecoder.read(zd8::gen2::Signal::LateralSourceUnits, uint32_t(now));
    return std::isfinite(r.value) ? r.value / 9.80665 : NAN;
  }
  double longG(Time now) const {
    const auto r = fuelDecoder.read(zd8::gen2::Signal::LongitudinalSourceUnits, uint32_t(now));
    return std::isfinite(r.value) ? r.value / 9.80665 : NAN;
  }
  bool accept(Model& state,const zd8::Packet& p,Time rx,bool queueLoss=false){
    const bool freshSession=!sequence.seen||sequence.session!=p.session;
    const auto gaps=sequence.gaps;
    if(!sequence.accept(p.session,p.sequence))return false;
    if(freshSession){extended=p.uptime_ms;offset=rx-extended;}
    else{extended+=uint32_t(p.uptime_ms-previous);offset=std::min(offset,rx-extended);}
    previous=p.uptime_ms;
    const bool ready=(p.flags&(zd8::kCanReady|zd8::kSourceSeen))==(zd8::kCanReady|zd8::kSourceSeen)
      &&p.health[zd8::DriverState]==1;
    if(freshSession||(valid&&!ready)){state.resetLink();fuelDecoder={};readings.reset();clearTurns();clearAlerts();stalk.reset();}
    valid=ready;state.packet(rx,queueLoss||sequence.gaps!=gaps);
    if(ready)for(unsigned i=0;i<p.count;++i){
      const auto& f=p.frames[i];
      const uint32_t age=p.uptime_ms-f.timestamp_ms;
      if(age>=0x80000000U)continue;
      const Time sampleAt=extended+offset-age;
      readings.observe(f,sampleAt);
      stalk.observe(f,sampleAt);   // 0x146 stalk and 0x241 cruise main; 0x241 still goes on to decodeSample
      if(!f.flags&&f.dlc==8){
        fuel.ingest(f,uint32_t(sampleAt));
        if(f.id==0x139){
          if(f.data[4]&0x10u)absAt=std::max(absAt,sampleAt);
          if(f.data[4]&0x20u)tcAt=std::max(tcAt,sampleAt);
        } else if(f.id==0x322&&(f.data[1]&0x80u)){
          brakeWarnAt=std::max(brakeWarnAt,sampleAt);
        }
      }
      if(f.id==0x390&&!f.flags&&f.dlc==8){
        if(f.data[6]&4)leftAt=std::max(leftAt,sampleAt);
        if(f.data[6]&8)rightAt=std::max(rightAt,sampleAt);
        fuelDecoder.ingest(f,p.uptime_ms,uint32_t(extended+offset));
        continue;
      }
      if(f.id==0x3ae&&!f.flags&&f.dlc==8){
        if(modeAt==missingTime||sampleAt>=modeAt){indicator=(f.data[3]>>4)&7;modeAt=sampleAt;}
        continue;
      }
      if(f.id==0x393||f.id==0x13b){
        fuelDecoder.ingest(f,p.uptime_ms,uint32_t(extended+offset));
        continue;
      }
      Sample sample{};if(decodeSample(f,sample))state.sample(sampleAt,sample);
    }
    return true;
  }
};
}
