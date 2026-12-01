#pragma once
#include "amoled_dashboard.h"
#include "touch_ui.h"
#include "recorder.h"

namespace zd8 { namespace pages {
constexpr const char *kVersion="v0.3.7";
inline int row_height(unsigned index) { return index==0 ? 36 : amoled::kH[index]; }
struct Tile {
  char label[3][24]{},value[3][24]{};
  uint8_t columns=1,size=3; uint16_t color=dashboard::kCyan;
};
struct View { recorder::Status record; bool imu_live=false; uint32_t link_gaps=0; char gear_text[3]{}; double fuel=NAN,extra[18]{},rpm=NAN,speed=NAN,oil=NAN,coolant=NAN,air=NAN,throttle=NAN,brake=NAN; int gear=-2,clutch=-1; float forward=0,right=0,pitch=0,roll=0,yaw=NAN; int left=-1,rightBlink=-1,driver=-1,passenger=-1; bool motion=false; uint32_t now=0; Tile rows[6]; char title[32]{},footer[48]{}; };
struct Hardware {
  recorder::Status record;
  bool panel=false,touch=false,imu=false,storage=false,saved=true,calibrated=false,motion_seen=false,bus_ok=false,wlan_connected=false;
  bool level_valid=false;
  float gravity[3]{},smooth_acc[3]{};
  float acc[3]{},gyro[3]{},bias[3]{};
  uint32_t motion_at=0,heap=0,rx_errors=0; int x=-1,y=-1;
  char sender[18]{}; uint8_t channel=6;
};
// Resolve apparent tilt in the plane perpendicular to the parked reference.
inline void level_angles(const float ref[3],const float acc[3],float &pitch,float &roll) {
  pitch=roll=NAN;
  const double n=hypot(hypot(ref[0],ref[1]),ref[2]);
  const double mag=hypot(hypot(acc[0],acc[1]),acc[2]);
  if(!(n>=0.8 && n<=1.2 && mag>0.3)) return;
  double u[]={ref[0]/n,ref[1]/n,ref[2]/n};
  // Project board X onto the level plane. Near vertical X, use board Y.
  unsigned axis=fabs(u[0])<0.95?0:1;
  double right[3];
  for(unsigned i=0;i<3;++i) right[i]=((i==axis?1.0:0.0)-u[axis]*u[i])/sqrt(1-u[axis]*u[axis]);
  double lateral=0,front=0,vertical=0;
  for(unsigned i=0;i<3;++i){
    lateral+=acc[i]*right[i];vertical+=acc[i]*u[i];
    front+=acc[i]*(u[(i+1)%3]*right[(i+2)%3]-u[(i+2)%3]*right[(i+1)%3]);
  }
  pitch=float(atan2(front,hypot(lateral,vertical))*57.2957795);
  roll=float(atan2(lateral,vertical)*57.2957795);
}
inline void copy(char *out,const char *s) { snprintf(out,24,"%s",s); }
inline void field(Tile &r,unsigned col,const char *label,const char *value) {
  copy(r.label[col],label); copy(r.value[col],value); if(col+1>r.columns) r.columns=uint8_t(col+1);
}
inline void count(char *out,uint32_t n) { snprintf(out,24,"%lu",(unsigned long)n); }
inline bool same(const Tile &a,const Tile &b) {
  return a.columns==b.columns && a.size==b.size && a.color==b.color &&
    !memcmp(a.label,b.label,sizeof(a.label)) && !memcmp(a.value,b.value,sizeof(a.value));
}
inline const char *kind(touchui::Kind k) {
  switch(k) { case touchui::Kind::Tap:return "TAP"; case touchui::Kind::Up:return "UP";
    case touchui::Kind::Down:return "DOWN";case touchui::Kind::Left:return "LEFT";
    case touchui::Kind::Right:return "RIGHT";default:return "--"; }
}
inline amoled::View telemetry_view(const dashboard::Telemetry &t,uint32_t now,bool paired,bool ready,bool recent) {
  auto v=amoled::make_view(t,now,paired,ready,false);
  if(t.link(now,paired,ready)==dashboard::Link::Live &&
     (!strcmp(v.rows[0].a,"LIVE") || !strcmp(v.rows[0].a,"DATA LOSS"))) {
    amoled::copy(v.rows[0].a,recent ? "DATA LOSS" : "LIVE");
    v.rows[0].color=recent ? dashboard::kAmber : dashboard::kCyan;
  }
  return v;
}
inline View make(const touchui::State &ui,const dashboard::Telemetry &t,const Hardware &h,
                 const touchui::Peaks &peaks,const touchui::Calibration &cal,uint32_t now,bool paired,bool ready,bool recent) {
  using namespace touchui; using gen2::Signal;
  View v; for(auto &n:v.extra)n=NAN; v.now=now; auto d=telemetry_view(t,now,paired,ready,recent);
  field(v.rows[0],0,"",kVersion); field(v.rows[0],1,"",d.rows[0].a); v.rows[0].color=d.rows[0].color;
  v.record=h.record; v.imu_live=h.imu && h.motion_seen && elapsed(now,h.motion_at)<250;
  v.link_gaps=t.tracking.gaps;
  auto &r=v.rows;
  if(t.link(now,paired,ready)==dashboard::Link::Live) {
    auto read=[&](Signal id) {auto a=t.signals.read(id,now);return a.status==gen2::Status::Candidate ? a.value : NAN;};
    v.yaw=float(read(Signal::YawDegS));
    auto flag=[&](Signal id) {double a=read(id);return isfinite(a)?int(a):-1;};
    v.left=flag(Signal::LeftBlink);v.rightBlink=flag(Signal::RightBlink);v.driver=flag(Signal::DriverDoorOpen);v.passenger=flag(Signal::PassengerDoorOpen);
    v.rpm=read(Signal::Rpm);v.speed=read(Signal::SpeedSourceUnits)*3.6;
    v.fuel=read(Signal::FuelPct)*0.5;
    v.forward=float(read(Signal::LongitudinalSourceUnits)/9.80665);
    v.right=float(-read(Signal::LateralSourceUnits)/9.80665);
    const Signal extra[]={Signal::SteeringDeg,Signal::ParkingBrakeCandidate,Signal::HighBeamCandidate,Signal::BrakeSwitch,Signal::AcClutch,Signal::AcRequestCandidate,Signal::FanOnCandidate,Signal::UnlockBitsCandidate,Signal::IndicatorMode,Signal::FuelRaw,Signal::AlternateSpeedSourceUnits,Signal::ReverseDuplicate,Signal::BrakeDuplicate,Signal::DriverDoorDuplicate,Signal::PassengerDoorDuplicate,Signal::HighBeamDuplicate};
    for(unsigned i=0;i<16;++i)v.extra[i]=read(extra[i]);
    if(peaks.seen){v.extra[16]=peaks.speed;v.extra[17]=peaks.rpm;}
    v.oil=read(Signal::OilC);v.coolant=read(Signal::CoolantC);v.air=read(Signal::AirC);
    v.throttle=read(Signal::AcceleratorPct);v.brake=read(Signal::BrakePressureEstimateKpa)*.01;
    const char *gear=d.rows[5].a;
    if(gear[0]) {
      v.gear_text[0]=gear[0]; // The dashboard decoder emits only R or 1 through 6.
      v.gear=gear[0]=='R' ? -1 : gear[0]-'0';
    } else if(flag(Signal::Neutral)==1) v.gear=0;
    v.clutch=!strcmp(d.rows[5].b,"DOWN") ? 1 : !strcmp(d.rows[5].b,"UP") ? 0 : -1;
  }
  v.motion=isfinite(v.forward) && isfinite(v.right) && t.link(now,paired,ready)==dashboard::Link::Live;
  // Desktop stimuli are vehicle-axis values; physical board mapping requires mounting calibration.
  v.pitch=v.roll=NAN;
  if(ui.screen==Screen::Info && ui.page==4 && h.level_valid && v.imu_live)
    level_angles(h.gravity,h.smooth_acc,v.pitch,v.roll);
  if(ui.screen==Screen::Info) {
    snprintf(v.title,sizeof(v.title),"Info - %s",kNames[ui.page]);
    snprintf(v.footer,sizeof(v.footer),"%u/%u  UP/DOWN pages  LEFT settings",unsigned(ui.page)+1,kPages);
    if(ui.page==7) return v;
    if(ui.page==0) {
      field(r[1],0,"SPEED km/h",d.rows[1].a);r[1].size=6;
      field(r[2],0,"ENGINE RPM",d.rows[2].a);r[2].size=6;
      field(r[3],0,"OIL C",d.rows[3].a);field(r[3],1,"COOL C",d.rows[3].b);field(r[3],2,"AIR C",d.rows[3].c);
      field(r[4],0,"THROTTLE %",d.rows[4].a);field(r[4],1,"BRAKE bar*",d.rows[4].b);
      field(r[5],0,"GEAR",d.rows[5].a);field(r[5],1,"CLUTCH",d.rows[5].b);
      char fuel[24]="--";if(isfinite(v.fuel))snprintf(fuel,sizeof(fuel),"%.1f",v.fuel);field(r[5],2,"FUEL L*",fuel);
    } else if(ui.page==1) {
      field(r[1],0,"CURRENT GEAR",d.rows[5].a);r[1].size=6;
      field(r[2],0,"ENGINE RPM",d.rows[2].a);r[2].size=6;
      field(r[3],0,"THR %",d.rows[4].a);field(r[3],1,"BAR*",d.rows[4].b);field(r[3],2,"CLUTCH",d.rows[5].b);
      field(r[4],0,"SPEED km/h",d.rows[1].a);field(r[4],1,"OIL C",d.rows[3].a);
      field(r[5],0,"PEDAL STATE",!strcmp(d.rows[5].b,"DOWN") ? "CLUTCH PRESSED" : !strcmp(d.rows[5].b,"UP") ? "CLUTCH RELEASED" : "--");r[5].size=2;
    } else if(ui.page==3) {
      field(r[1],0,"OIL C",d.rows[3].a);field(r[1],1,"COOLANT C",d.rows[3].b);r[1].size=4;
      field(r[2],0,"INTAKE AIR C",d.rows[3].c);r[2].size=4;
      const Signal signals[]={Signal::FuelPct,Signal::SteeringDeg,Signal::DriverDoorOpen};
      const char *labels[]={"FUEL %","STEERING deg","DRIVER DOOR"};
      for(unsigned i=0;i<3;++i) {
        char value[24]="--";const auto reading=t.signals.read(signals[i],now);
        if(t.link(now,paired,ready)==dashboard::Link::Live && reading.status==gen2::Status::Candidate) {
          if(i==2) copy(value,reading.value==1 ? "OPEN" : "CLOSED");
          else snprintf(value,sizeof(value),"%.0f",reading.value);
        }
        field(r[3+i],0,labels[i],value);r[3+i].size=3;
      }
    } else if(ui.page==2) {
      field(r[1],0,"SPEED km/h",d.rows[1].a);r[1].size=6;
      field(r[2],0,"ENGINE RPM",d.rows[2].a);r[2].size=6;
      field(r[3],0,"GEAR",d.rows[5].a);field(r[3],1,"THR %",d.rows[4].a);field(r[3],2,"BAR*",d.rows[4].b);
      char speed[24]="--",rpm[24]="--";
      if(peaks.seen) { snprintf(speed,sizeof(speed),"%.0f",peaks.speed);snprintf(rpm,sizeof(rpm),"%.0f",peaks.rpm); }
      field(r[4],0,"PEAK km/h",speed);field(r[4],1,"PEAK RPM",rpm);
      field(r[5],0,"SINCE RESET / BOOT","Tap to reset peaks");r[5].size=2;
    } else {
      const bool valid=h.imu && h.motion_seen && elapsed(now,h.motion_at)<250;
      const char *axes[]={"X","Y","Z"};
      for(unsigned i=0;i<3;++i) {
        char label[24],value[24]="--";snprintf(label,sizeof(label),"ACCEL %s g",axes[i]);
        if(valid) snprintf(value,sizeof(value),"%+.2f",double(h.acc[i]));
        field(r[1],i,label,value);
        snprintf(label,sizeof(label),"GYRO %s",axes[i]);copy(value,"--");
        if(valid) snprintf(value,sizeof(value),"%+.1f",double(h.gyro[i]-h.bias[i]));
        field(r[2],i,label,value);r[2].size=2;
      }
      field(r[3],0,"GYRO UNITS / AXES","deg/s | board axes");r[3].size=2;
      field(r[4],0,"GYRO ZERO",h.calibrated ? "SAVED" : "NOT SET");
      field(r[5],0,"ACCEL INCLUDES GRAVITY",valid ? "IMU LIVE" : "IMU UNAVAILABLE");r[5].size=2;
    }
    return v;
  }
  snprintf(v.footer,sizeof(v.footer),"RIGHT or tap header: Back");
  if(ui.screen==Screen::Settings) {
    snprintf(v.title,sizeof(v.title),"Settings");
    const char *labels[]={"DISPLAY","PAGES","DEVICE","MOTION","RADIO"};
    const char *values[]={"Brightness >","Home / pages >","Self check >","Mount / gyro zero >","Connections >"};
    for(unsigned i=0;i<5;++i) { field(r[i+1],0,labels[i],values[i]);r[i+1].size=2; }
  } else if(ui.screen==Screen::Audio) {
    snprintf(v.title,sizeof(v.title),"Settings - Audio");
  } else if(ui.screen==Screen::Brightness) {
    snprintf(v.title,sizeof(v.title),"Settings - Brightness");
    char percent[24];snprintf(percent,sizeof(percent),"%u%%",unsigned(ui.settings.brightness)*100/255);
    field(r[1],0,"BRIGHTNESS",percent);r[1].size=5;
    field(r[2],0,"DRAG THE SLIDER BELOW","LOW                  HIGH");r[2].size=1;
    field(r[3],0,"SLIDER","");
    field(r[4],0,"DISPLAY PREFERENCE",h.saved ? "SAVED" : "SAVE FAILED");r[4].size=2;
    field(r[5],0,"MINIMUM 6%","Release to save");r[5].size=2;
  } else if(ui.screen==Screen::Pages) {
    snprintf(v.title,sizeof(v.title),"Settings - Home / pages");
    for(unsigned i=0;i<5;++i) {
      const bool on=ui.settings.enabled & (1u<<i);
      field(r[i+1],0,kNames[i],on ? "ON" : "OFF");field(r[i+1],1,"SET HOME",ui.settings.home==i ? "HOME" : "Tap");
      r[i+1].size=2;r[i+1].color=on ? dashboard::kCyan : dashboard::kGrey;
    }
    snprintf(v.footer,sizeof(v.footer),"%s",*ui.notice ? ui.notice : !h.saved ? "SAVE FAILED (session only)" : "Tap left: enable | right: home");
  } else if(ui.screen==Screen::Check) {
    snprintf(v.title,sizeof(v.title),"Settings - Self check");
    field(r[1],0,"PANEL INIT",h.panel ? "OK" : "FAIL");field(r[1],1,"TOUCH INIT",h.touch ? "OK" : "FAIL");
    field(r[2],0,"IMU",h.imu && h.motion_seen && elapsed(now,h.motion_at)<250 ? "LIVE" : "NO DATA");field(r[2],1,"STORAGE",h.storage && h.saved ? "OK" : "FAIL");
    char xy[24]="--";if(h.x>=0 && h.y>=0) snprintf(xy,sizeof(xy),"%d, %d",h.x,h.y);field(r[3],0,"TAP TO ALIGN TOUCH Y",xy);r[3].size=2;
    char n[24];count(n,ui.gestures);field(r[4],0,"GESTURES",n);field(r[4],1,"LAST",kind(ui.last_gesture));r[4].size=2;
    char check[24];snprintf(check,sizeof(check),"BUS %s / HEAP %luK",h.bus_ok ? "OK" : "FAIL",(unsigned long)(h.heap/1024));
    field(r[5],0,check,"Tap to recheck");r[5].size=2;
  } else if(ui.screen==Screen::Calibrate) {
    snprintf(v.title,sizeof(v.title),"Settings - Mount zero");
    const char *status=cal.status==Calibration::Sampling ? (cal.age<Calibration::settle_ms?"SETTLING":cal.motion_seen&&!cal.count?"WAITING FOR STILLNESS":"SAMPLING") : cal.status==Calibration::Done ? (h.saved ? "COMPLETE" : "SAVE FAILED") : cal.status==Calibration::Moved ? "MOVED - RETRY" : cal.status==Calibration::Timeout ? "TOO FEW SAMPLES" : h.level_valid ? "SAVED LEVEL" : "NOT SET";
    field(r[1],0,"MOUNT LEVEL + GYRO",status);r[1].size=2;
    field(r[2],0,"KEEP VEHICLE PARKED","Engine idle is OK");r[2].size=2;
    for(unsigned i=0;i<3;++i) { char b[24];snprintf(b,sizeof(b),"%+.2f",double(h.bias[i]));field(r[3],i,i==0 ? "BIAS X" : i==1 ? "BIAS Y" : "BIAS Z",b);r[3].size=2; }
    char n[24];snprintf(n,sizeof(n),"%u",cal.count);field(r[4],0,"SAMPLES",n);r[4].size=2;
    field(r[5],0,"SET PARKED LEVEL",recorder::busy(v.record.phase) ? "Stop recording first" : !h.imu ? "IMU unavailable" : cal.status==Calibration::Sampling ? "Please wait" : "Tap to calibrate");r[5].size=2;
  } else {
    snprintf(v.title,sizeof(v.title),"Settings - Connections");
    field(r[1],0,recorder::busy(v.record.phase) ? "STOP RECORDING FIRST" : h.saved ? "TAP TO SWITCH + REBOOT" : "SOURCE SAVE FAILED",ui.simulator_source ? "LILYGO SIMULATOR" : "VEHICLE GATEWAY");r[1].size=2;
    char age[24]="--",channel[24];if(t.seen) snprintf(age,sizeof(age),"%lu ms",(unsigned long)elapsed(now,t.last_rx));
    snprintf(channel,sizeof(channel),"ESP-NOW CH %u",unsigned(h.channel));field(r[2],0,channel,t.seen ? "SOURCE SEEN" : "WAITING");field(r[2],1,"PACKET AGE",age);r[2].size=2;
    char gaps[24],errors[24];count(gaps,t.tracking.gaps);count(errors,h.rx_errors);field(r[3],0,"TOTAL GAPS",gaps);field(r[3],1,"RX ERRORS",errors);r[3].size=2;
    field(r[4],0,"WLAN",h.wlan_connected ? "Connected" : "Not connected");r[4].size=2;
    field(r[5],0,"BLUETOOTH","Off");r[5].size=2;
  }
  return v;
}
template<class Canvas> void text(Canvas &c,const char *s,int center,int y,int size,int width,uint16_t color) {
  const int length=int(strlen(s)); while(size>1 && length*6*size>width) --size;
  amoled::text(c,s,center,y,size,color);
}
template<class Canvas> void render(Canvas &c,const View &v,unsigned index,const touchui::State &ui) {
  using namespace dashboard;
  const auto &r=v.rows[index];c.fillScreen(kBlack);
  if(index==0) {
    text(c,r.value[0],66,2,1,132,kGrey);text(c,r.value[1],267,1,2,196,r.color);
    text(c,v.title,184,18,2,344,kWhite);return;
  }
  c.fillRect(12,0,344,1,kLine);
  if(ui.screen==touchui::Screen::Brightness && index==3) {
    c.fillRect(24,24,320,12,kLine);const int w=(int(ui.settings.brightness)-16)*320/239;
    c.fillRect(24,24,w,12,kCyan);c.fillRect(20+w,18,8,24,kWhite);return;
  }
  const int width=368/int(r.columns);
  for(unsigned i=0;i<r.columns;++i) {
    const int center=int(i)*width+width/2;
    text(c,r.label[i],center,8,2,width-8,kGrey);
    text(c,r.value[i],center,32,r.size,width-8,r.color);
  }
}
}} // namespace zd8::pages
