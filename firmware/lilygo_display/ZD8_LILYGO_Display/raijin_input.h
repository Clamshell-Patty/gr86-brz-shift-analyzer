#pragma once
#include "capture_protocol.h"
#include "can_readings.h"
#include "gen2_decoder.h"
#include "raijin_model.h"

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
public:
  zd8::SequenceTracker sequence{};
  zd8::CanReadings readings;
  void reset(){sequence={};previous=0;extended=offset=0;valid=false;fuelDecoder={};readings.reset();}
  zd8::gen2::Reading fuelPercent(Time now) const {
    return fuelDecoder.read(zd8::gen2::Signal::FuelPct,uint32_t(now));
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
    if(freshSession||(valid&&!ready)){state.resetLink();fuelDecoder={};readings.reset();}
    valid=ready;state.packet(rx,queueLoss||sequence.gaps!=gaps);
    if(ready)for(unsigned i=0;i<p.count;++i){
      const auto& f=p.frames[i];
      const uint32_t age=p.uptime_ms-f.timestamp_ms;
      if(age>=0x80000000U)continue;
      const Time sampleAt=extended+offset-age;
      readings.observe(f,sampleAt);
      if(f.id==0x393){
        fuelDecoder.ingest(f,p.uptime_ms,uint32_t(extended+offset));
        continue;
      }
      Sample sample{};if(decodeSample(f,sample))state.sample(sampleAt,sample);
    }
    return true;
  }
};
}
