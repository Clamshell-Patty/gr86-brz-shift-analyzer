#pragma once
#include "display_dashboard.h"
#include <stdlib.h>

namespace zd8 { namespace touchui {
constexpr unsigned kPages=8;
constexpr const char *kNames[kPages]={"Overview","Gear","Track","G-force","Attitude","Controls","Readings","Recorder"};
enum class RecordAction : uint8_t { None, Start, Stop, Flag };
constexpr int button_top(int index) { return 120+80*index; }
inline RecordAction record_hit(int x,int y) {
  if(x<12 || x>=356) return RecordAction::None;
  const RecordAction actions[]={RecordAction::Start,RecordAction::Stop,RecordAction::Flag};
  for(int i=0;i<3;++i) if(y>=button_top(i) && y<button_top(i)+68) return actions[i];
  return RecordAction::None;
}
enum class Screen : uint8_t { Info, Settings, Brightness, Pages, Check, Calibrate, Connections, Audio };
enum class Kind : uint8_t { None, Tap, Up, Down, Left, Right };
struct Event { Kind kind=Kind::None; int x=0,y=0,end_x=0,end_y=0; };
struct Gesture {
  bool active=false; int x=0,y=0,last_x=0,last_y=0,travel=0;
  uint32_t start=0,last=0;
  Event feed(bool down,int px,int py,uint32_t now) {
    if(down && (px<0 || px>=368 || py<0 || py>=448)) return {};
    if(down) {
      if(!active) { active=true; x=px; y=py; start=now; travel=0; }
      last_x=px; last_y=py; last=now;
      const int distance=abs(px-x)+abs(py-y); if(distance>travel) travel=distance;
      return {};
    }
    if(!active || elapsed(now,last)<30) return {};
    active=false; Event e; e.x=x; e.y=y; e.end_x=last_x; e.end_y=last_y;
    const int dx=last_x-x,dy=last_y-y,ax=abs(dx),ay=abs(dy);
    if(ax>=50 && ax*2>ay*3) e.kind=dx<0 ? Kind::Left : Kind::Right;
    else if(ay>=50 && ay*2>ax*3) e.kind=dy<0 ? Kind::Up : Kind::Down;
    else if(travel<=18 && elapsed(now,start)<700) e.kind=Kind::Tap;
    return e;
  }
};
struct Settings {
  uint8_t brightness=160, enabled=255, home=0;
  uint8_t volume=55,g_voice=1; uint16_t down_rpm=1700,up_rpm=3500,warn_rpm=7200;
  void validate() {
    if(brightness<16) brightness=16;
    if(volume>100)volume=100;g_voice=g_voice?1:0;
    if(down_rpm<500||down_rpm>8000)down_rpm=1700;
    if(up_rpm<=down_rpm||up_rpm>8500)up_rpm=down_rpm+100;
    if(warn_rpm<=up_rpm||warn_rpm>9000)warn_rpm=up_rpm+100;
    if(!enabled) enabled=1;
    if(home>=kPages || !(enabled & (1u<<home))) {
      for(uint8_t i=0;i<kPages;++i) if(enabled & (1u<<i)) { home=i; break; }
    }
  }
  bool operator==(const Settings &s) const { return brightness==s.brightness && enabled==s.enabled && home==s.home && volume==s.volume && g_voice==s.g_voice && down_rpm==s.down_rpm && up_rpm==s.up_rpm && warn_rpm==s.warn_rpm; }
};
inline int row_at(int y) {
  const int starts[]={36,124,216,296,368},ends[]={120,208,288,360,432};
  for(int i=0;i<5;++i) if(y>=starts[i] && y<ends[i]) return i;
  return -1;
}
struct VerticalMap {
  int16_t top=88,bottom=368;
  bool valid() const { return abs(top-88)<=72 && abs(bottom-368)<=72 && bottom-top>=195; }
  int apply(int y) const {
    if(!valid()) return y;
    const int value=88+int(lround(double(y-top)*280/(bottom-top)));
    return value<0?0:value>447?447:value;
  }
};
struct State {
  VerticalMap touch_map,pending_map;
  uint8_t align_step=0;
  bool save_map=false;
  bool simulator_source=false, switch_source=false;
  RecordAction record_action=RecordAction::None;
  Settings settings; Screen screen=Screen::Info; uint8_t page=0;
  uint32_t gestures=0; Kind last_gesture=Kind::None;
  bool calibrate_requested=false, reset_peaks=false, check_requested=false, voice_test=false;
  const char *notice="";
  void boot() { settings.validate(); page=settings.home; }
  void next(int direction) {
    for(unsigned i=0;i<kPages;++i) {
      page=uint8_t((int(page)+direction+int(kPages))%int(kPages));
      if(settings.enabled & (1u<<page)) break;
    }
  }
  bool slider(int start_y,int px) {
    if(screen!=Screen::Brightness || start_y<180 || start_y>288) return false;
    px=px<24 ? 24 : px>344 ? 344 : px;
    settings.brightness=uint8_t(16+(px-24)*239/320); return true;
  }
  void handle(const Event &e) {
    if(e.kind==Kind::None) return;
    ++gestures; last_gesture=e.kind; notice="";
    if(align_step){
      if(e.kind==Kind::Right){align_step=0;return;}
      if(e.kind!=Kind::Tap || abs(e.x-184)>64) return;
      if(align_step==1 && abs(e.y-88)<=72){pending_map.top=int16_t(e.y);align_step=2;}
      else if(align_step==2 && abs(e.y-368)<=72){pending_map.bottom=int16_t(e.y);align_step=pending_map.valid()?3:1;}
      else if(align_step==3){
        if(abs(pending_map.apply(e.y)-224)<=14){save_map=true;align_step=0;}
        else align_step=1;
      }
      return;
    }
    if(screen==Screen::Check && e.kind==Kind::Tap && e.y>=200 && e.y<270 && e.end_y>=200 && e.end_y<270){
      align_step=1;return;
    }
    // Capture the slider gesture; its horizontal drag must never navigate Back.
    if(slider(e.y,e.end_x)) return;
    if(screen==Screen::Info) {
      if(e.kind==Kind::Up) next(1);
      else if(e.kind==Kind::Down) next(-1);
      else if(e.kind==Kind::Left) screen=Screen::Settings;
      else if(e.kind==Kind::Tap && page==7 && record_hit(e.x,e.y)==record_hit(e.end_x,e.end_y))
        record_action=record_hit(e.x,e.y);
      else if(e.kind==Kind::Tap && page==6 && row_at(e.y)==4 && row_at(e.end_y)==4) reset_peaks=true;
      return;
    }
    if(e.kind==Kind::Right || (e.kind==Kind::Tap && e.y<32 && e.end_y<32)) {
      screen=screen==Screen::Settings ? Screen::Info : Screen::Settings; return;
    }
    if(e.kind!=Kind::Tap) return;
    if(screen==Screen::Settings){
      int row=(e.y-44)/64,end=(e.end_y-44)/64;
      if(e.y<44||e.end_y<44||row<0||row>=6||row!=end)return;
      const Screen targets[]={Screen::Brightness,Screen::Pages,Screen::Check,Screen::Calibrate,Screen::Connections,Screen::Audio};
      screen=targets[row];if(screen==Screen::Check)check_requested=true;return;
    }
    if(screen==Screen::Connections && e.y>=44 && e.y<114 && e.end_y>=44 && e.end_y<114){
      switch_source=true;return;
    }
    if(screen==Screen::Audio){
      int row=row_at(e.y);if(row<0||row_at(e.end_y)!=row)return;
      int delta=e.x<184?-100:100;
      if(row==0){int v=int(settings.volume)+(delta<0?-10:10);settings.volume=uint8_t(v<0?0:v>100?100:v);}
      if(row==1){int n=int(settings.down_rpm)+delta;if(n>=500&&n<int(settings.up_rpm))settings.down_rpm=uint16_t(n);}
      if(row==2){int n=int(settings.up_rpm)+delta;if(n>int(settings.down_rpm)&&n<int(settings.warn_rpm))settings.up_rpm=uint16_t(n);}
      if(row==3){int n=int(settings.warn_rpm)+delta;if(n>int(settings.up_rpm)&&n<=9000)settings.warn_rpm=uint16_t(n);}
      if(row==4){if(e.x<184)voice_test=true;else settings.g_voice=!settings.g_voice;}
      return;
    }
    if(screen==Screen::Pages) {
      const int item=(e.y-48)/47, end=(e.end_y-48)/47;
      if(e.y<48 || e.end_y<48 || (e.y-48)%47>=42 || (e.end_y-48)%47>=42 || item<0 || item>=int(kPages) || item!=end) return;
      const uint8_t bit=uint8_t(1u<<item);
      if(e.x>=184) {settings.enabled|=bit;settings.home=uint8_t(item);}
      else if(settings.enabled!=bit) settings.enabled^=bit;
      settings.validate();if(!(settings.enabled&(1u<<page))) page=settings.home;
      return;
    }
    if(screen==Screen::Calibrate && e.y>=356 && e.y<426 && e.end_y>=356 && e.end_y<426){calibrate_requested=true;return;}
    const int row=row_at(e.y); if(row<0 || row_at(e.end_y)!=row) return;
    if(screen==Screen::Settings) {
      const Screen targets[]={Screen::Brightness,Screen::Pages,Screen::Check,Screen::Calibrate,Screen::Connections};
      screen=targets[row]; if(screen==Screen::Check) check_requested=true;
    } else if(screen==Screen::Pages) {
      const uint8_t bit=uint8_t(1u<<row);
      if(e.x>=184) { settings.enabled|=bit; settings.home=uint8_t(row); }
      else if(settings.enabled==bit) { notice="Keep one page enabled"; return; }
      else settings.enabled^=bit;
      settings.validate(); if(!(settings.enabled & (1u<<page))) page=settings.home;
    }
    else if(screen==Screen::Check && row==4) check_requested=true;
  }
};
struct RecentLoss {
  uint32_t counters[10]{},at=0; bool seen=false;
  void observe(const dashboard::Telemetry &t,uint32_t local,uint32_t now) {
    const uint32_t values[]={t.tracking.gaps,local,t.latest.health[Rejected],t.latest.health[DriverMissed],
      t.latest.health[DriverOverrun],t.latest.health[BusErrors],t.latest.health[CaptureDrops],
      t.latest.health[SendEnqueueFailures],t.latest.health[SendCallbackFailures],t.tracking.rejected};
    for(unsigned i=0;i<10;++i) {
      const uint32_t delta=values[i]-counters[i];
      if(delta && delta<0x80000000u) { at=now; seen=true; }
      counters[i]=values[i];
    }
  }
  bool active(uint32_t now) const { return seen && elapsed(now,at)<2000; }
};
struct Peaks {
  double speed=0,rpm=0; bool seen=false; uint64_t session=0;
  void update(const dashboard::Telemetry &t,uint32_t now) {
    if(t.seen && session!=t.latest.session) { *this=Peaks{}; session=t.latest.session; }
    if(t.link(now,true,true)!=dashboard::Link::Live) return;
    const auto s=t.signals.read(gen2::Signal::SpeedSourceUnits,now),r=t.signals.read(gen2::Signal::Rpm,now);
    if(s.status!=gen2::Status::Candidate || r.status!=gen2::Status::Candidate) return;
    if(!isfinite(s.value) || !isfinite(r.value) || s.value<0 || s.value*3.6>999 || r.value<0 || r.value>9999) return;
    seen=true; if(s.value*3.6>speed) speed=s.value*3.6; if(r.value>rpm) rpm=r.value;
  }
};
struct Calibration {
  enum Status : uint8_t { Idle, Sampling, Done, Moved, Timeout };
  Status status=Idle; uint32_t started=0; unsigned count=0;
  double sum[3]{},square[3]{},acc_sum[3]{},acc_square[3]{};
  float bias[3]{},gravity[3]{};
  uint32_t window_start=0;
  void start(uint32_t now) { *this=Calibration{}; status=Sampling; started=now; }
  static constexpr unsigned required=24;
  static constexpr uint32_t settle_ms=450, timeout_ms=8500;
  static constexpr double gyro_noise_dps=9.0, accel_noise_g=0.18;
  uint32_t age=0;
  bool motion_seen=false;
  void tick(uint32_t now) {
    age=elapsed(now,started);
    if(status==Sampling && age>=timeout_ms) status=motion_seen?Moved:Timeout;
  }
  void retry_window() {
    count=0;motion_seen=true;
    for(unsigned i=0;i<3;++i) sum[i]=square[i]=acc_sum[i]=acc_square[i]=0;
  }
  void sample(const float *acc,const float *gyro) {
    if(status!=Sampling || age<settle_ms) return;
    double norm=0;
    for(unsigned i=0;i<3;++i) {
      if(!isfinite(acc[i]) || !isfinite(gyro[i]) || fabs(gyro[i])>40) { retry_window(); return; }
      norm+=double(acc[i])*acc[i]; sum[i]+=gyro[i]; square[i]+=double(gyro[i])*gyro[i];
      acc_sum[i]+=acc[i]; acc_square[i]+=double(acc[i])*acc[i];
    }
    if(norm<0.55*0.55 || norm>1.50*1.50) { retry_window(); return; }
    if(!count) window_start=age;
    ++count;
    if(count<required || age-window_start<1200) return;
    double mean_norm2=0;
    for(unsigned i=0;i<3;++i) {
      const double mean=sum[i]/count,am=acc_sum[i]/count;
      // Alternating idle vibration averages out. Persistent rotation would become a false zero.
      if(fabs(mean)>3.0 || square[i]/count-mean*mean>gyro_noise_dps*gyro_noise_dps ||
         acc_square[i]/count-am*am>accel_noise_g*accel_noise_g) { retry_window(); return; }
      bias[i]=float(mean); gravity[i]=float(am); mean_norm2+=am*am;
    }
    if(mean_norm2<0.80*0.80 || mean_norm2>1.20*1.20){retry_window();return;}
    status=Done;
  }
};
}} // namespace zd8::touchui
