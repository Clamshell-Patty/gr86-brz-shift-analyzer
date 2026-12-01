#pragma once
#include "touch_ui.h"

// v0.3.4 desktop experiment. No hardware renderer integration yet.
namespace zd8 { namespace touchui {
struct SwipeMotion {
  bool dragging=false, settling=false, blocked=false;
  int axis=0, offset=0, from=0, to=0, direction=0;
  uint32_t released=0;
  State origin, destination;
  bool visible() const { return dragging || settling; }
  int extent() const { return axis==1 ? 368 : 448; }
  void feed(State &ui,Gesture &g,bool down,int x,int y,uint32_t now) {
    if(settling) {
      if(down) blocked=true;
      const uint32_t age=elapsed(now,released);
      if(age>=180) {
        if(to) ui=destination;
        settling=false;offset=0;
      } else {
        const float t=float(age)/180.0f, left=1-t;
        offset=from+int(float(to-from)*(1-left*left*left));
      }
      return;
    }
    if(blocked) { if(!down) blocked=false; return; }
    const auto event=g.feed(down,x,y,now);
    if(down && g.active) {
      if(ui.slider(g.y,x)) return;
      const int dx=g.last_x-g.x,dy=g.last_y-g.y;
      if(!dragging) {
        if(abs(dx)>=8 && abs(dx)*2>abs(dy)*3) axis=1;
        else if(abs(dy)>=8 && abs(dy)*2>abs(dx)*3) axis=2;
        else return;
      }
      const int delta=axis==1 ? dx : dy;
      if(delta==0) {offset=0;return;}
      const Kind kind=axis==1 ? (delta<0 ? Kind::Left : Kind::Right) : (delta<0 ? Kind::Up : Kind::Down);
      State candidate=ui;Event navigation;navigation.kind=kind;
      navigation.x=g.x;navigation.y=g.y;navigation.end_x=x;navigation.end_y=y;
      candidate.handle(navigation);
      if(candidate.page==ui.page && candidate.screen==ui.screen) {
        offset=0;return;
      }
      if(!dragging) origin=ui;
      dragging=true;destination=candidate;direction=delta<0 ? -1 : 1;
      offset=delta<-extent() ? -extent() : delta>extent() ? extent() : delta;
      return;
    }
    if(dragging) {
      if(g.active) return; // Same release debounce as the touch firmware.
      dragging=false;settling=true;released=now;from=offset;
      // Short drags return home, including a drag reversed back to its origin.
      to=abs(offset)>=50 ? direction*extent() : 0;
      return;
    }
    const State before=ui;
    ui.handle(event);
    if(event.kind==Kind::Tap && before.screen!=ui.screen){
      origin=before;destination=ui;ui=before;axis=1;
      direction=(destination.screen==Screen::Settings || destination.screen==Screen::Info)?1:-1;
      from=offset=0;to=direction*extent();released=now;settling=true;
    }
  }
};
}} // namespace zd8::touchui
