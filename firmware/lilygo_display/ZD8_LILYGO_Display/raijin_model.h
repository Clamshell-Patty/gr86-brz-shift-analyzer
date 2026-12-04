#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace raijin {
using Time = int64_t;
constexpr Time missingTime = -1000000000;
constexpr int ceilingRpm = 7000;
constexpr unsigned historySize = 32;
enum class Link { Wait, Live, Loss, Stale, Lost };
enum class Phase { Idle, Armed, Seek, Pending };
enum class Rank { Perfect, Great, Good, Miss, OverRev, NoScore };
enum class Tag { None, Held, Can, Disagree };
enum class Reason { None, Gap, Lost, NoLock, NoOrigin, Clipped, NoFree, Retracted };
inline const char* rankName(Rank r) {
  static const char* const names[]={"PERFECT","GREAT","GOOD","MISS","OVER-REV","NO SCORE"};
  return names[int(r)];
}
inline const char* reasonName(Reason r) {
  static const char* const names[]={"","SIGNAL GAP","SIGNAL LOST","NO LOCK","NO ORIGIN","EVIDENCE CLIPPED","NO FREE PHASE","RETRACTED"};
  return names[int(r)];
}
inline int jsRound(double n){return int(std::floor(n+.5));}
inline double target(double speed,int gear) {
  static constexpr double ratios[]={0,3.626,2.189,1.541,1.213,1.0,.767};
  return gear<1||gear>6||!(speed>=0)?NAN:speed/3.6*60/(3.14159265358979323846*(18*.0254+2*.215*.40))*4.1*ratios[gear];
}
inline int inferred(double speed,int rpm,double tolerance) {
  if(!(speed>=5)||rpm<600||rpm>9999)return 0;
  int found=0;for(int g=1;g<=6;++g)if(std::abs(rpm/target(speed,g)-1)<=tolerance){if(found)return 0;found=g;}
  return found;
}
// Public input is a time-stamped, decoded sample. No simulated clutch travel reaches the judge.
struct Sample { uint16_t id; int a,b,c; };
struct Note { int from=0,to=0,sync=0; Rank rank=Rank::NoScore; };
struct Result : Note {
  Reason reason=Reason::None; double gap=0,targetLock=0;
  int points=0,mult=1; bool sealed=false;
};
struct Overlay { bool active=false; Result rec{}; Time at=0,until=0,sealedAt=missingTime; };
struct Session {
  int score=0,shown=0,combo=0,best=0,shifts=0; uint32_t syncSum=0;
  uint64_t total=0; Note history[historySize]{};
  void add(Note n){history[total%historySize]=n;++total;}
};
struct View {
  Link link=Link::Wait;Phase phase=Phase::Idle;Tag tag=Tag::None;
  double rpm=NAN,speed=NAN,pedal=NAN,kpa=NAN,oil=NAN,cool=NAN;
  int clutch=-1,ref=0,can=0;char gear='-';bool dim=false,reverse=false;
};
struct Screen { Time now=0; uint32_t frame=0; Session session{}; Overlay overlay{}; View view{}; };
template<class T,int Capacity> struct Ring {
  T values[Capacity]{}; int64_t count=0;
  int64_t oldest() const {return std::max<int64_t>(0,count-Capacity);}
  bool has(int64_t s)const{return s>=oldest()&&s<count;}
  T& at(int64_t s){return values[s%Capacity];}
  const T& at(int64_t s)const{return values[s%Capacity];}
  Time last()const{return count?at(count-1).t:missingTime;}
  void add(const T& s){if(s.t>last()){at(count)=s;++count;}}
};
struct Rpm {Time t;int rpm,pedal,neutral;int speed100;};
struct Speed {Time t;int speed100;};
struct Control {Time t;int clutch,gear;};
struct Timed {
  Time t=missingTime; double value=NAN;
  void put(Time stamp,double v){if(stamp>=t){t=stamp;value=v;}}
  double get(Time now,int ttl)const{return now-t<=ttl?value:NAN;}
};
struct Signals {Timed rpm,speed,pedal,kpa,gear,clutch,neutral,rev,oil,cool;};
struct Attempt {
  bool active=false,seek=false,launch=false,freeSeen=false,sawNeutral=false,overflow=false;
  int origin=0,runGear=0,gaps=0; int64_t firstSeq=0,runSeq=0;
  Time press=0,release=0,offSince=missingTime,runAt=0;
  Time gapStart[4]{},gapEnd[4]{};double rpmIn=NAN;
  void gap(Time a,Time b){if(gaps<4){gapStart[gaps]=a;gapEnd[gaps++]=b;}else overflow=true;}
};
class Model {
  Ring<Rpm,512> rpm; Ring<Speed,256> speed; Ring<Control,128> control;
  Signals sig; Attempt attempt; bool pending=false; Time deadline=0,lockAt=0;
  Time baseAt=missingTime,candidateAt=0,lastCt=missingTime,lastRt=missingTime,lastRx=missingTime,lossAt=missingTime;
  int base=0,candidate=0,lastClutch=-1;
  int64_t ri=0,si=0,ci=0;
  double speedAt(Time t) {
    si=std::max(si,speed.oldest());
    while(si+1<speed.count&&speed.at(si+1).t<=t)++si;
    if(!speed.has(si))return NAN;
    const auto a=speed.at(si);if(a.t>t)return NAN;
    if(si+1<speed.count){const auto b=speed.at(si+1);if(b.t-a.t>100)return NAN;
      return (a.speed100+double(b.speed100-a.speed100)*(t-a.t)/(b.t-a.t))/100.;}
    return t-a.t<=25?a.speed100/100.:NAN;
  }
  void noCall(Reason reason,int to=0){
    const int from=attempt.origin;attempt.active=false;pending=false;
    Result r;r.from=from;r.to=to;r.reason=reason;r.rank=Rank::NoScore;
    auto& u=screen.overlay;u={true,r,screen.now,screen.now+1700,missingTime};screen.session.add(r);
  }
  static int multiplier(int combo){return std::max(1,std::min(8,combo));}
  static int comboAfter(int combo,Rank rank){
    if(rank==Rank::Perfect||rank==Rank::Great)return std::min(255,combo+1);
    return rank==Rank::Good?combo:0;
  }
  static int points(Rank r,int m){const int b[]={100,60,25,0,0,0};return b[int(r)]*m;}
  void seal(){
    if(!pending)return;
    pending=false;auto& u=screen.overlay;auto& r=u.rec;auto& s=screen.session;
    r.sealed=true;s.combo=comboAfter(s.combo,r.rank);r.mult=multiplier(s.combo);r.points=points(r.rank,r.mult);
    s.best=std::max(s.best,s.combo);s.score=std::min(999999,s.score+r.points);
    if(r.rank!=Rank::OverRev){s.shifts=std::min(65535,s.shifts+1);s.syncSum=uint32_t(std::min<uint64_t>(UINT32_MAX,uint64_t(s.syncSum)+r.sync));}
    s.add(r);u.sealedAt=screen.now;u.until=screen.now+1800;
  }
  void onControl(const Control& c){
    const Time prev=lastCt;lastCt=c.t;
    const bool gap=prev!=missingTime&&c.t-prev>150;
    if(attempt.active&&gap)attempt.gap(prev,c.t);
    if(pending&&c.t>=lockAt){
      const auto rec=screen.overlay.rec;
      if(c.gear==rec.to)seal();
      else if(c.gear>=1&&c.gear<=6&&c.gear!=rec.from){attempt.origin=rec.from;noCall(Reason::Retracted,rec.to);}
    }
    const int before=lastClutch;lastClutch=c.clutch;
    if(before==-1||before==c.clutch)return;
    if(!c.clutch){if(attempt.active&&!attempt.seek){attempt.seek=true;attempt.release=c.t;}return;}
    seal();screen.overlay.active=false;attempt=Attempt{};
    auto& a=attempt;a.active=true;a.press=c.t;a.firstSeq=ri;
    const double gear=sig.gear.get(screen.now,500);
    a.origin=base&&c.t-baseAt<=8000?base:std::isfinite(gear)?int(gear):0;
    a.rpmIn=sig.rpm.get(screen.now,200);a.launch=!(sig.speed.get(screen.now,200)>=12);a.freeSeen=a.origin==0;
    if(gap)a.gap(prev,c.t);
    if(lastRt!=missingTime&&c.t-lastRt>60)a.gap(lastRt,c.t);
  }
  void locked(Time t,double kmh){
    auto& a=attempt;const int g=a.runGear;
    if(!a.origin&&!a.sawNeutral){noCall(Reason::NoOrigin,g);return;}
    if(g==a.origin){a.active=false;return;}
    const auto lo=std::max(a.firstSeq,rpm.oldest());
    int64_t onset=a.runSeq;int misses=0,forced=0;bool edge=false;
    for(int64_t i=a.runSeq;;--i){
      const auto j=i-1;if(j<lo){edge=onset-lo<=2;break;}
      const auto& curr=rpm.at(i);const auto& prev=rpm.at(j);
      if(curr.t-prev.t>60||prev.speed100<0)break;
      const auto& earlier=rpm.at(std::max(lo,j-1));
      const double rate=double(curr.rpm-earlier.rpm)*1000/std::max<Time>(1,curr.t-earlier.t);
      const double e=prev.rpm-target(prev.speed100/100.,g);int pedal=0;
      for(auto m=i;m>=lo&&rpm.at(m).t>=prev.t-80;--m)pedal=std::max(pedal,rpm.at(m).pedal);
      const bool toward=(e<0&&rate>0)||(e>0&&rate<0);
      const bool pulled=toward&&((rate>300&&pedal<13&&prev.rpm>1300)||rate<-(700+.5*prev.rpm));
      if(pulled||std::abs(e)<=150){onset=j;misses=0;forced+=pulled;}
      else if(++misses>2)break;
    }
    if(!forced)onset=a.runSeq;
    const auto& at=rpm.at(onset);const Time start=std::min(at.t,a.release)-100;
    bool hit=a.overflow;for(int k=0;k<a.gaps;++k)if(a.gapEnd[k]>=start&&a.gapStart[k]<=t)hit=true;
    if(hit){noCall(Reason::Gap,g);return;}
    if(edge){noCall(lo>a.firstSeq?Reason::Clipped:Reason::NoFree,g);return;}
    Result r;r.from=a.origin;r.to=g;r.targetLock=target(kmh,g);
    const double desired=target(at.speed100/100.,g);r.gap=at.rpm-desired;
    const double entry=std::isfinite(a.rpmIn)?a.rpmIn:rpm.at(lo).rpm;
    const double step=std::max(400.,std::abs(r.targetLock-entry));
    r.sync=std::max(0,std::min(100,jsRound(100*(1-std::max(0.,std::abs(r.gap)-120)/step))));
    r.rank=(desired>ceilingRpm||r.targetLock>ceilingRpm)?Rank::OverRev:r.sync>=90?Rank::Perfect:r.sync>=70?Rank::Great:r.sync>=40?Rank::Good:Rank::Miss;
    r.mult=multiplier(comboAfter(screen.session.combo,r.rank));r.points=points(r.rank,r.mult);
    a.active=false;pending=true;lockAt=t;deadline=t+2500;
    screen.overlay={true,r,screen.now,screen.now+3900,missingTime};
  }
  void onRpm(int64_t seq){
    auto& p=rpm.at(seq);const Time t=p.t,prev=lastRt;lastRt=t;
    const double kmh=speedAt(t);p.speed100=std::isfinite(kmh)?jsRound(kmh*100):-1;
    const int g=inferred(kmh,p.rpm,.06);
    if(lastClutch==0&&!p.neutral){
      if(g&&g==candidate){if(t-candidateAt>=200){base=g;baseAt=t;}}
      else {candidate=g;candidateAt=t;}
    }else {candidate=0;if(p.neutral&&lastClutch==0)base=0;}
    auto& a=attempt;if(!a.active)return;
    if(prev!=missingTime&&t-prev>60){a.gap(prev,t);a.runGear=0;}
    if(!std::isfinite(kmh)){a.runGear=0;return;}
    a.sawNeutral|=p.neutral!=0;
    if(a.launch){if(a.seek&&t-a.release>300)a.active=false;return;}
    if(!a.freeSeen){
      if(std::abs(p.rpm/target(kmh,a.origin)-1)>.05){
        if(a.offSince==missingTime)a.offSince=t;
        if(t-a.offSince>=40)a.freeSeen=true;
      }else a.offSince=missingTime;
    }
    const int lock=kmh>=12?inferred(kmh,p.rpm,.05):0;bool steady=false;
    if(lock&&rpm.has(seq-5)){
      const auto& past=rpm.at(seq-5);const Time dt=t-past.t;
      if(past.speed100>=0&&dt>0&&dt<90){
        const double de=(p.rpm-target(kmh,lock))-(past.rpm-target(past.speed100/100.,lock));
        steady=std::abs(de*1000/dt)<=800;
      }
    }
    if(a.freeSeen&&lock&&steady){if(lock!=a.runGear){a.runGear=lock;a.runAt=t;a.runSeq=seq;}}
    else a.runGear=0;
    if(!a.seek)return;
    if(a.runGear&&t-a.runAt>=150&&t>=a.release+100)locked(t,kmh);
    else if(!a.freeSeen&&t>=a.release+300)a.active=false;
    else if(t-a.release>2000){
      if(p.neutral||(a.sawNeutral&&sig.neutral.value==1)||kmh<12)a.active=false;
      else noCall(Reason::NoLock);
    }
  }
  void process(){
    const Time now=screen.now;Time horizon=INT64_MAX;
    for(Time t:{rpm.last(),speed.last(),control.last()})if(now-t<=400)horizon=std::min(horizon,t);
    if(horizon!=INT64_MAX){
      ri=std::max(ri,rpm.oldest());ci=std::max(ci,control.oldest());
      while(true){
        const bool r=rpm.has(ri)&&rpm.at(ri).t<=horizon,c=control.has(ci)&&control.at(ci).t<=horizon;
        if(!r&&!c)break;
        if(c&&(!r||control.at(ci).t<=rpm.at(ri).t))onControl(control.at(ci++));else onRpm(ri++);
      }
    }
    if(pending&&now>=deadline)seal();
    if(attempt.active&&lastRx!=missingTime&&now-lastRx>1000)noCall(Reason::Lost);
  }
  void makeView(Time t){
    auto& v=screen.view;v=View{};
    v.rpm=sig.rpm.get(t,200);v.speed=sig.speed.get(t,200);v.pedal=sig.pedal.get(t,200);v.kpa=sig.kpa.get(t,200);
    v.link=lastRx==missingTime?Link::Wait:t-lastRx>3000?Link::Lost:!std::isfinite(v.rpm)||!std::isfinite(v.speed)?Link::Stale:t-lossAt<2000?Link::Loss:Link::Live;
    const double c=sig.clutch.get(t,500),g=sig.gear.get(t,500);
    v.clutch=std::isfinite(c)?int(c):-1;v.can=std::isfinite(g)?int(g):0;
    const bool held=base&&t-baseAt<=8000;v.ref=held?base:v.can;v.reverse=sig.rev.get(t,500)==1;
    if(v.reverse)v.gear='R';else if(sig.neutral.get(t,200)==1)v.gear='N';
    else if(v.clutch==1&&v.ref){v.gear=char('0'+v.ref);v.dim=true;v.tag=Tag::Held;}
    else if(held&&candidate==base){v.gear=char('0'+base);if(v.can!=base)v.tag=Tag::Disagree;}
    else if(v.can){v.gear=char('0'+v.can);v.tag=Tag::Can;}
    v.phase=attempt.active?(attempt.launch?Phase::Idle:attempt.seek?Phase::Seek:Phase::Armed):pending?Phase::Pending:Phase::Idle;
    v.oil=sig.oil.get(t,2000);v.cool=sig.cool.get(t,2000);
  }
public:
  Screen screen;
  void resetLink(){
    sig=Signals{};rpm.count=speed.count=control.count=0;ri=ci=si=0;
    base=candidate=0;lastClutch=-1;lastRt=lastCt=lastRx=baseAt=lossAt=missingTime;
    attempt=Attempt{};pending=false;screen.overlay.active=false;screen.view=View{};
  }
  void resetSession(){resetLink();screen=Screen{};}
  void packet(Time at,bool loss=false){lastRx=at;if(loss)lossAt=at;}
  void sample(Time t,const Sample& f){
    switch(f.id){
    case 0x040:sig.rpm.put(t,f.a);sig.pedal.put(t,f.b/2.55);sig.neutral.put(t,f.c);rpm.add({t,f.a,f.b,f.c,-1});break;
    case 0x139:{const double kmh=f.a*.015694*3.6;sig.speed.put(t,kmh);sig.kpa.put(t,f.b*128);speed.add({t,jsRound(kmh*100)});break;}
    case 0x241:sig.gear.put(t,f.a>=1&&f.a<=6?double(f.a):NAN);sig.clutch.put(t,f.b);control.add({t,f.b,f.a});break;
    case 0x228:sig.rev.put(t,f.a);break;
    case 0x345:sig.oil.put(t,f.a-40);sig.cool.put(t,f.b-40);break;
    }
  }
  // LILYGO v0.5.11: rebuild the view from the newest samples without advancing the frame or its
  // animations, so a reading can go to the phone as soon as it arrives instead of at the next frame.
  void refresh(Time now,Time viewAt=missingTime){
    screen.now=now;process();makeView(viewAt==missingTime?now:viewAt);
  }
  void tick(Time now,Time viewAt=missingTime){
    screen.now=now;++screen.frame;process();
    if(screen.overlay.active&&now>screen.overlay.until)screen.overlay.active=false;
    auto& s=screen.session;if(s.shown<s.score)s.shown+=(s.score-s.shown+3)/4;
    makeView(viewAt==missingTime?now:viewAt);
  }
};
}
