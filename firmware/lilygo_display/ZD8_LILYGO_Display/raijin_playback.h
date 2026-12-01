#pragma once
#include "raijin_model.h"
#include "raijin_demo.h"

namespace raijin {
class Playback {
  unsigned scene=0,index=0;int position=0;
public:
  static constexpr unsigned count=sizeof(demo::scenes)/sizeof(demo::scenes[0]);
  unsigned current() const{return scene;}
  int elapsedMs() const{return position;}
  void start(Model& model,unsigned selected=0){
    scene=selected%count;index=0;position=0;model.resetLink();model.tick(0);
  }
  void tick(Model& model){
    const auto& s=demo::scenes[scene];
    if(position>=s.duration){start(model,scene+1);return;}
    position+=50;const uint16_t ids[]={0,0x040,0x139,0x241,0x228,0x345};
    while(index<s.count){
      const auto& e=demo::events[s.first+index];if(e.rx>position)break;
      if(e.flags&128)model.packet(e.rx,(e.flags&64)!=0);
      model.sample(e.t,{ids[e.flags&7],e.a,e.b,e.c});++index;
    }
    model.tick(position);
  }
};
}
