#pragma once
#include "display_dashboard.h"

namespace zd8 { namespace amoled {
constexpr int kWidth=368, kHeight=448, kTileHeight=84, kRows=6;
constexpr int kY[kRows]={0,36,124,216,296,368};
constexpr int kH[kRows]={32,84,84,72,64,64};
struct Row { char a[16]{}, b[16]{}, c[16]{}; uint16_t color=dashboard::kWhite; };
struct View { Row rows[kRows]; };
inline void copy(char *dst,const char *src) { snprintf(dst,16,"%s",src); }
inline bool same(const Row &a,const Row &b) {
  return a.color==b.color && !strcmp(a.a,b.a) && !strcmp(a.b,b.b) && !strcmp(a.c,b.c);
}
inline View make_view(const dashboard::Telemetry &t,uint32_t now,bool paired,bool ready,bool fault) {
  using namespace dashboard; using gen2::Signal;
  const auto d=dashboard::make_view(t,now,paired,ready,fault);
  View v;
  copy(v.rows[0].a,d.banner); v.rows[0].color=d.banner_color;
  copy(v.rows[1].a,d.speed); copy(v.rows[2].a,d.rpm);
  copy(v.rows[3].a,d.oil); copy(v.rows[3].b,d.coolant); copy(v.rows[3].c,d.air);
  copy(v.rows[4].a,d.pedal); copy(v.rows[4].b,"--");
  copy(v.rows[5].a,d.gear); copy(v.rows[5].b,"--");
  if(t.link(now,paired,ready)==Link::Live) {
    number(v.rows[4].b,sizeof(v.rows[4].b),t.signals.read(Signal::BrakePressureEstimateKpa,now),0.01,0,326.4);
    const auto c=t.signals.read(Signal::ClutchPressed,now);
    if(c.status==gen2::Status::Candidate) copy(v.rows[5].b,c.value==1 ? "DOWN" : "UP");
  }
  return v;
}
template<class Canvas> void text(Canvas &c,const char *s,int center,int y,int scale,uint16_t color) {
  c.setTextSize(scale); c.setTextColor(color); c.setCursor(center-int(strlen(s))*6*scale/2,y); c.print(s);
}
// A reusable 368x84 RGB565 tile; no full framebuffer or per-frame allocation.
template<class Canvas> void render_row(Canvas &c,unsigned index,const Row &r) {
  using namespace dashboard;
  c.fillScreen(kBlack);
  if(index==0) {
    text(c,"LAB ONLY",55,8,1,kAmber); text(c,r.a,244,6,2,r.color); return;
  }
  c.fillRect(12,0,344,1,kLine);
  if(index==1 || index==2) {
    text(c,index==1 ? "SPEED  km/h" : "ENGINE  RPM",184,7,2,kGrey);
    text(c,r.a,184,30,6,kWhite); return;
  }
  if(index==3) {
    const char *labels[]={"OIL C","COOL C","AIR C"}; const char *values[]={r.a,r.b,r.c};
    for(int i=0;i<3;++i) { text(c,labels[i],61+i*123,9,2,kGrey); text(c,values[i],61+i*123,34,3,kCyan); }
    return;
  }
  text(c,index==4 ? "THROTTLE %" : "GEAR",92,8,2,kGrey);
  text(c,index==4 ? "BRAKE bar*" : "CLUTCH",276,8,2,kGrey);
  text(c,r.a,92,32,3,kCyan); text(c,r.b,276,32,3,kCyan);
}
}} // namespace zd8::amoled
