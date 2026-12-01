#pragma once
#include <stdint.h>
#include <math.h>
namespace zd8 { namespace voice {
enum Clip : uint8_t { Online,Oil,Cold,Hot,T60,T80,T100,T120,Down,Up,Rpm,G4,G6,G8,G1,Coolant };
enum Category : uint8_t { Startup,Temperature,Shifting,Force,WaterTemperature,Test,Categories };
struct Message {Clip clips[3]{};uint8_t count=0,priority=0;Category category=Startup;uint32_t at=0;};
inline Message message(Category c,Clip a,uint32_t now,uint8_t priority,Clip b=Online,Clip d=Online,unsigned n=1){
 Message m; m.category=c;m.clips[0]=a;m.clips[1]=b;m.clips[2]=d;m.count=uint8_t(n);m.priority=priority;m.at=now;return m;
}
// One pending phrase per category: fresh events replace old ones, never pile up.
struct Pending {
 Message slots[Categories]{};
 void put(Message m){
  if(!m.count||m.category>=Categories)return;
  const auto &old=slots[m.category];
  if(old.count&&old.priority>m.priority&&uint32_t(m.at-old.at)<=5000)return;
  slots[m.category]=m;
 }
 bool take(uint32_t now,Message &m){int best=-1;
  for(int i=0;i<Categories;++i){auto &s=slots[i];
   if(s.count && uint32_t(now-s.at)>((s.category==Startup||s.category==Temperature||s.category==WaterTemperature)?15000u:5000u))s.count=0;
   if(s.count&&(best<0||s.priority>slots[best].priority))best=i;
  }
  if(best<0)return false;m=slots[best];slots[best].count=0;return true;
 }
 void clearTelemetry(){slots[WaterTemperature].count=slots[Temperature].count=slots[Shifting].count=slots[Force].count=0;}
};
struct Config {int down=1700,up=3500,rpm=7200;bool g=true;};
struct Sample {bool live=false;double oil=NAN,coolant=NAN,rpm=NAN,g=NAN,speed=NAN,next=NAN;int gear=-2,clutch=-1;};
// Thresholds fire once per crossing, rearming beyond a dead band on the other side.
struct Crossing {
 bool seen=false,up_armed=false,down_armed=false;
 int feed(double value,double threshold,double dead){
  if(!isfinite(value)){seen=false;return 0;}
  if(!seen){seen=true;up_armed=value<threshold;down_armed=value>=threshold;return 0;}
  if(value<=threshold-dead)up_armed=true;
  if(value>=threshold+dead)down_armed=true;
  if(up_armed&&value>=threshold){up_armed=false;return 1;}
  if(down_armed&&value<threshold){down_armed=false;return -1;}
  return 0;
 }
};
struct SpokenTemperature {
 bool announced=false;
 Crossing crossings[4];
 template<class Emit> void update(uint32_t now,double value,Category category,Clip label,Emit emit){
  const int temps[]={60,80,100,120};int hit=-1,fall=-1;
  for(int i=0;i<4;++i){int e=crossings[i].feed(value,temps[i],3);if(e==1)hit=i;if(e==-1&&fall<0)fall=i;}
  if(fall>=0)hit=fall;
  if(isfinite(value)&&!announced){
   announced=true;int nearest=0;for(int i=1;i<4;++i)if(fabs(value-temps[i])<fabs(value-temps[nearest]))nearest=i;
   Clip c=value<60?Cold:value>120?Hot:Clip(T60+nearest);
   emit(message(category,label,now,2,c,Online,2));
  }else if(hit>=0){
   Clip c=Clip(T60+hit);emit(message(category,label,now,2,c,value<60?Cold:Hot,(value<60||value>120)?3:2));
  }
 }
 void resetInputs(){for(auto &edge:crossings)edge={};}
};
struct Policy {
 bool online=false;SpokenTemperature oil,coolant;Crossing rpm[3],force[4];Config prior;
 template<class Emit> void tick(uint32_t now,bool finished,const Config &cfg,const Sample &s,Emit emit){
  if(!finished)return;
  if(!online){emit(message(Startup,Online,now,5));online=true;}
  if(cfg.down!=prior.down||cfg.up!=prior.up||cfg.rpm!=prior.rpm){for(auto &x:rpm)x={};prior=cfg;}
  if(!s.live){resetInputs();return;}
  oil.update(now,s.oil,Temperature,Oil,emit);
  coolant.update(now,s.coolant,WaterTemperature,Coolant,emit);
  int low=rpm[0].feed(s.rpm,cfg.down,150),up=rpm[1].feed(s.rpm,cfg.up,150),high=rpm[2].feed(s.rpm,cfg.rpm,150);
  if(high==1)emit(message(Shifting,Rpm,now,4,Rpm,Online,2));
  else if(up==1&&s.gear>=1&&s.gear<6&&s.clutch==0)emit(message(Shifting,Up,now,3,Up,Online,2));
  else if(low==-1&&s.gear>1&&s.gear<=6&&s.clutch==0&&s.speed>2&&isfinite(s.next)&&s.next<=6500)
   emit(message(Shifting,Down,now,3,Down,Online,2));
  int ghit=-1;const double gs[]={.4,.6,.8,1.};
  for(int i=0;i<4;++i)if(force[i].feed(cfg.g?s.g:NAN,gs[i],.08)==1)ghit=i;
  if(ghit>=0)emit(message(Force,Clip(G4+ghit),now,1));
 }
 void resetInputs(){oil.resetInputs();coolant.resetInputs();for(auto &x:rpm)x={};for(auto &x:force)x={};}
};
}}
