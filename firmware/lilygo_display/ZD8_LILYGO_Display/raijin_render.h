#pragma once
#include "raijin_model.h"
#include "raijin_art.h"
#include <cstdio>
#include <cstring>

namespace raijin {
using Color=uint32_t;
// Alcy1 palette, shared with the phone dashboard. amber, purple and blue keep their
// roles but reuse the accent, grey and green colours.
constexpr Color bg=0x000000,barBg=0x0b0f0d,line=0x26282b,dim=0x5a5d62,grey=0x8b8f96,
 white=0xffffff,cyan=0xffffff,yellow=0xffd500,green=0x3ddc84,amber=0xffd500,
 red=0xc8323c,purple=0x8b8f96,blue=0x3ddc84,ghost=0x141816;
inline Color rankColor(Rank r){
  static const Color c[]={yellow,green,cyan,grey,red,dim};return c[int(r)];
}
inline Color nearColor(double error){return error<=150?green:error<=400?yellow:purple;}
inline uint16_t pack(Color c){return uint16_t(((c>>8)&0xf800)|((c>>5)&0x07e0)|((c>>3)&31));}
inline double laneX(double r){return 96+(std::min(7500.,std::max(1000.,r))-1000)*218/6500;}
enum Align {Left,Center,Right};
class Canvas {
  uint16_t* pixels;
  static unsigned codepoint(const char*& s){
    unsigned a=uint8_t(*s++);if(a<128)return a;
    int n=a<224?1:2; a &= n==1?31:15;
    while(n--&&*s)a=(a<<6)|(uint8_t(*s++)&63);return a;
  }
  static const art::Glyph* glyph(int px,int weight,unsigned code){
    // The atlas is grouped by type size. Find its first entry once per character range.
    size_t lo=0,hi=sizeof(art::glyphs)/sizeof(art::glyphs[0]);
    const int key=px*1000+weight;
    while(lo<hi){const size_t m=(lo+hi)/2;const auto& g=art::glyphs[m];
      if(g.size*1000+g.weight<key)lo=m+1;else hi=m;}
    for(size_t i=lo;i<sizeof(art::glyphs)/sizeof(art::glyphs[0]);++i){
      const auto& g=art::glyphs[i];if(g.size!=px||g.weight!=weight)break;if(g.code==code)return &g;
    }
    return nullptr;
  }
  static const art::Label* label(const char* s,int px,Align align){
    size_t lo=0,hi=sizeof(art::labels)/sizeof(*art::labels);
    while(lo<hi){
      const size_t mid=(lo+hi)/2;const auto& a=art::labels[mid];
      const int cmp=a.size!=px?a.size-px:a.alignment!=align?a.alignment-align:std::strcmp(a.text,s);
      if(!cmp)return &a;
      if(cmp<0)lo=mid+1;else hi=mid;
    }
    return nullptr;
  }
  static double kerning(int style,unsigned left,unsigned right){
    if(!left)return 0;
    const uint32_t pair=(left<<16)|right;
    for(const auto& range:art::kernRanges)if(range[0]==style){
      unsigned lo=range[1],hi=lo+range[2];
      while(lo<hi){const unsigned m=(lo+hi)/2;const auto& k=art::kerns[m];
        if(k.pair==pair)return k.adjust;if(k.pair<pair)lo=m+1;else hi=m;}
      break;
    }
    return 0;
  }
  void textMask(int index,int x,int y,Color color,unsigned ink){
    const auto& m=art::masks[index];const auto* a=art::alpha+m.offset;x+=m.x;y+=m.y;
    uint16_t last=pack(bg);const uint16_t* colors=art::paletteColors[art::fontPalette[ink][0]];
    for(int j=0;j<m.h;++j)for(int i=0;i<m.w;++i){
      const unsigned coverage=*a++;if(!coverage||unsigned(x+i)>=320||unsigned(y+j)>=170)continue;
      auto& pixel=pixels[(y+j)*320+x+i];
      if(pixel!=last){
        last=pixel;colors=nullptr;
        for(unsigned s=0;s<sizeof(art::surfaceColors)/sizeof(*art::surfaceColors);++s)if(pack(art::surfaceColors[s])==last){
          colors=art::paletteColors[art::fontPalette[ink][s]];break;
        }
      }
      if(colors)pixel=colors[coverage];else dot(x+i,y+j,color,art::fontCoverage[ink][coverage]);
    }
  }
public:
  explicit Canvas(uint16_t* p):pixels(p){}
  void dot(int x,int y,Color c,unsigned a=255){
    if(unsigned(x)>=320||unsigned(y)>=170||!a)return;
    auto& dest=pixels[y*320+x];if(a==255){dest=pack(c);return;}
    unsigned r=dest>>11,g=(dest>>5)&63,b=dest&31;
    r=(r<<3)|(r>>2);g=(g<<2)|(g>>4);b=(b<<3)|(b>>2);
    if(dest==pack(bg)){r=0;g=0;b=0;}
    else if(dest==pack(barBg)){r=11;g=15;b=13;}
    const unsigned inv=255-a;
    r=((c>>16)*a+r*inv+127)/255;g=(((c>>8)&255)*a+g*inv+127)/255;b=((c&255)*a+b*inv+127)/255;
    dest=uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3));
  }
  void rect(int x,int y,int w,int h,Color c,unsigned a=255){
    const int endX=std::min(320,x+w),endY=std::min(170,y+h);x=std::max(0,x);y=std::max(0,y);
    if(endX<=x||endY<=y)return;
    const uint16_t color=pack(c);
    for(int j=y;j<endY;++j){
      if(a==255)std::fill(pixels+320*j+x,pixels+320*j+endX,color);
      else for(int i=x;i<endX;++i)dot(i,j,c,a);
    }
  }
  void mask(int index,int x,int y,Color c){
    const auto& m=art::masks[index];const auto* a=art::alpha+m.offset;x+=m.x;y+=m.y;
    for(int j=0;j<m.h;++j)for(int i=0;i<m.w;++i){const unsigned coverage=*a++;if(coverage)dot(x+i,y+j,c,coverage);}
  }
  void panel(int index,int x,int y){
    const auto& p=art::panels[index];const auto* run=art::runs+p.offset;
    unsigned remaining=0;uint16_t color=0;
    for(int j=0;j<p.h;++j){
      auto* out=pixels+(y+j)*320+x;unsigned left=p.w;
      while(left){
        if(!remaining){remaining=*run++;color=*run++;}
        const unsigned n=std::min(left,remaining);std::fill(out,out+n,color);out+=n;left-=n;remaining-=n;
      }
    }
  }
  double measure(const char* s,int px,int weight=700){
    if(weight==700)if(const auto* a=label(s,px,Left))return a->width;
    double w=0;unsigned previous=0;
    while(*s){const unsigned k=codepoint(s);const auto* g=glyph(px,weight,k);if(g)w+=g->advance+kerning(px*1000+weight,previous,k);previous=k;}return w;
  }
  void text(const char* s,double x,double y,int px,Color color,Align align=Left,int weight=700){
    unsigned ink=0;while(ink+1<sizeof(art::inks)/sizeof(*art::inks)&&art::inks[ink]!=color)++ink;
    if(weight==700)if(const auto* a=label(s,px,align)){textMask(a->mask,jsRound(x),jsRound(y),color,ink);return;}
    if(align!=Left)x-=measure(s,px,weight)/(align==Center?2:1);
    const int baseline=jsRound(y);
    unsigned previous=0;
    while(*s){const unsigned k=codepoint(s);const auto* g=glyph(px,weight,k);
      if(g){x+=kerning(px*1000+weight,previous,k);const int quarter=jsRound(x*4);
        textMask(g->mask+(quarter&3),quarter>>2,baseline,color,ink);x+=g->advance;}
      previous=k;
    }
  }
  void rounded(double x,double y,double w,double h,double radius,Color c){
    // Only the variable-width temperature badge uses an uncached rounded rectangle.
    for(int j=int(std::floor(y));j<int(std::ceil(y+h));++j)for(int i=int(std::floor(x));i<int(std::ceil(x+w));++i){
      const double dx=std::max(0.,std::abs(i+.5-x-w/2)-(w/2-radius));
      const double dy=std::max(0.,std::abs(j+.5-y-h/2)-(h/2-radius));
      const double edge=std::max(std::max(x-i-.5,i+.5-x-w),std::max(y-j-.5,j+.5-y-h));
      const double sd=std::max(edge,std::sqrt(dx*dx+dy*dy)-radius);
      dot(i,j,c,unsigned(jsRound(std::max(0.,std::min(1.,.5-sd))*255)));
    }
  }
  void flyingPoints(int points,double tick,const char* value){
    const double x=250+20*tick/7,y=123-111*tick/7;const int phase=jsRound(tick);
    if(phase>=0&&phase<7&&std::abs(tick-phase)<.001){
      for(const auto& entry:art::flights)if(entry[0]==points){
        unsigned ink=0;while(art::inks[ink]!=yellow)++ink;
        textMask(entry[1]+phase,int(std::floor(x)),int(std::floor(y)),yellow,ink);return;
      }
    }
    text(value,x,y,12,yellow,Center);
  }
  void stroke(double x0,double y0,double x1,double y1,Color col,double alpha){
    const double dx=x1-x0,dy=y1-y0,len=dx*dx+dy*dy;
    for(int j=int(std::floor(std::min(y0,y1)-1));j<=int(std::ceil(std::max(y0,y1)+1));++j)
      for(int i=int(std::floor(std::min(x0,x1)-1));i<=int(std::ceil(std::max(x0,x1)+1));++i){
        static const double sample[][2]={{.375,.125},{.875,.375},{.125,.625},{.625,.875}};
        int count=0;
        for(const auto& s:sample){const double x=i+s[0]-x0,y=j+s[1]-y0,p=x*dx+y*dy,dist=x*dy-y*dx;
          if(p>=0&&p<=len&&dist*dist<=.25*len)++count;}
        if(count)dot(i,j,col,unsigned(jsRound(255*alpha*count/4)));
      }
  }
  void spinner(int x,int y,int f){
    mask(art::ring,x,y,dim);mask(art::spin0+std::min(f,79),x,y,cyan);
  }
};
inline void seven(Canvas& c,char ch,int x,int y,int w,int h,int t,Color on,Color off){
  static const char* const digits[]={"abcdef","bc","abged","abgcd","fgbc","afgcd","afgedc","abc","abcdefg","abcdfg"};
  const char* set=ch>='0'&&ch<='9'?digits[ch-'0']:ch=='-'?"g":"";
  const double hh=h*.5,g=std::max(1.,t*.25);
  const double boxes[][4]={{x+t*.5+g,double(y),w-t-2*g,double(t)},{double(x+w-t),y+t*.5+g,double(t),hh-t-g},
    {double(x+w-t),y+hh+t*.5,double(t),hh-t-g},{x+t*.5+g,double(y+h-t),w-t-2*g,double(t)},
    {double(x),y+hh+t*.5,double(t),hh-t-g},{double(x),y+t*.5+g,double(t),hh-t-g},{x+t*.5+g,y+hh-t*.5,w-t-2*g,double(t)}};
  for(int i=0;i<7;++i){const auto& r=boxes[i];c.rect(jsRound(r[0]),jsRound(r[1]),jsRound(r[2]),jsRound(r[3]),std::strchr(set,'a'+i)?on:off);}
}
inline double randomUnit(uint32_t& seed){
  uint32_t a=(seed+=0x6d2b79f5U);uint32_t t=(a^(a>>15))*(a|1U);
  t^=t+(t^(t>>7))*(t|61U);return (t^(t>>14))/4294967296.;
}
inline void top(Canvas& c,const Screen& d){
  auto& s=d.session;const auto f=d.frame;char buf[40];
  c.rect(0,0,320,16,barBg);c.mask(art::logo,4,2,yellow);c.text("ALCY1",15,12,11,yellow);
  const int n=std::min(8,s.combo);
  for(int i=0;i<8;++i)c.rect(66+i*8,5,6,6,i>=n?0x202321:n==8?(f%2?white:yellow):i<3?cyan:i<6?green:yellow);
  if(n>=2){std::snprintf(buf,sizeof(buf),"×%d",n);c.text(buf,134,12,11,n>=8?yellow:white);}
  if(s.shown>=1000)std::snprintf(buf,sizeof(buf),"%d,%03d",s.shown/1000,s.shown%1000);else std::snprintf(buf,sizeof(buf),"%d",s.shown);
  const bool cap=s.score>=999999;c.text(buf,298,12,13,cap?yellow:white,Right);if(cap)c.text("MAX",236,12,9,yellow,Right);
  const auto link=d.view.link;
  if(link!=Link::Lost||f%10<5)c.mask(art::link,310,8,link==Link::Live?green:link==Link::Lost?red:link==Link::Wait?grey:amber);
  if(n>=4){
    // Straight light streak with three small twinkles, as drawn by zig() on the Alcy1 page.
    uint32_t seed=(f>>1)*7+3;const Color col=n==8?yellow:cyan;const double alpha=(f>>1)%2?1:.55;
    const unsigned a=unsigned(jsRound(255*alpha));c.stroke(0,16,320,16,col,alpha);
    for(int i=1;i<4;++i){const double p=i/4.+(randomUnit(seed)-.5)*.1,x=320*p,k=1+5*.12*randomUnit(seed);
      c.rect(jsRound(x-k),16,jsRound(2*k),1,col,a);c.rect(jsRound(x),jsRound(16-k),1,jsRound(2*k),col,a);}
  }
}
inline void left(Canvas& c,const View& v){
  const double values[]={v.clutch<0?NAN:double(v.clutch),v.kpa/12800,v.pedal/100};
  const Color colors[]={amber,red,blue};
  for(int i=0;i<3;++i){int x=3+i*5;c.rect(x,21,4,106,0x171918);
    if(!std::isfinite(values[i])){for(int y=21;y<127;y+=6)c.rect(x,y,4,2,dim);}
    else {int h=jsRound(106*std::max(0.,std::min(1.,values[i])));c.rect(x,127-h,4,h,colors[i]);}}
  if(v.clutch==0)c.rect(3,124,4,3,green);
  // Neutral and the gap between gears show only the unlit segments, so nothing flashes during shifts.
  if(v.gear=='R'){char s[]={v.gear,0};c.text(s,51,81,64,amber,Center);}
  else seven(c,v.gear>='1'&&v.gear<='6'?v.gear:' ',32,22,38,60,8,v.dim?0x606864:white,ghost);
  char b[22];if(v.tag!=Tag::None){
    if(v.tag==Tag::Disagree){if(v.can)std::snprintf(b,sizeof(b),"CAN %d",v.can);else std::snprintf(b,sizeof(b),"CAN –");}
    else std::snprintf(b,sizeof(b),"%s",v.tag==Tag::Can?"CAN":"HELD");
    c.text(b,51,94,9,v.tag==Tag::Disagree?amber:grey,Center);}
  if(std::isfinite(v.speed))std::snprintf(b,sizeof(b),"%d",jsRound(v.speed));else std::snprintf(b,sizeof(b),"--");
  c.text(b,51,119,24,std::isfinite(v.speed)?white:dim,Center);c.text("km/h",51,129,9,grey,Center);c.rect(87,19,1,112,line);
}
inline void heading(Canvas& c,const Screen& d,bool high){
  const auto& v=d.view;const char* name="DRIVE";const char* sub="";Color col=grey;
  if(v.link==Link::Wait){name="WAITING";sub="no telemetry yet";col=amber;}
  else if(v.link==Link::Lost){name="NO LINK";sub="gateway silent > 3 s";col=red;}
  else if(v.link==Link::Stale){name="STALE DATA";sub="rpm or speed too old";col=amber;}
  else if(v.phase==Phase::Armed){name="CLUTCH";sub=high?"down target over 7000":"match the note";col=amber;}
  else if(v.phase==Phase::Seek){name="SYNC";sub="reading the lock";col=cyan;}
  else if(v.phase==Phase::Pending){name="LOCKING";sub="waiting for CAN gear";col=cyan;}
  else if(v.gear=='N'){name="COAST";col=green;sub="neutral";}
  else if(v.gear=='R'){name="REVERSE";col=amber;}
  const bool armed=v.phase==Phase::Armed;
  if(armed&&d.frame%4<2)c.mask(art::clutch,95,26,amber);
  c.text(name,armed?101:93,31,13,col);if(*sub)c.text(sub,93,42,9,dim);
  char b[24];if(std::isfinite(v.rpm))std::snprintf(b,sizeof(b),"%4d",jsRound(v.rpm));else std::snprintf(b,sizeof(b),"----");
  for(int i=0;i<4;++i)seven(c,b[i],252+16*i,20,13,22,3,!std::isfinite(v.rpm)?dim:v.rpm>=ceilingRpm?red:white,ghost);
}
struct Target {int gear=0;double rpm=NAN;};
inline void lane(Canvas& c,const Screen& d,Target down,Target up){
  const auto& v=d.view;bool armed=v.clutch==1;c.panel(armed?art::plane1:art::plane0,90,44);
  if(v.speed>=5)for(int g=1;g<=6;++g){
    if(v.ref&&(g==v.ref-1||g==v.ref+1))continue;
    const double r=target(v.speed,g);if(r<1000||r>7500)continue;
    const int x=jsRound(laneX(r));const bool cur=g==v.ref;
    c.rect(x,57,1,cur?27:5,cur?cyan:0x3c413f);char b[]={char('0'+g),0};c.text(b,x,54,9,cur?cyan:0x4d5451,Center,600);}
  for(const auto& t:{down,up}){
    if(!t.gear)continue;
    const int x=jsRound(laneX(t.rpm)),shift=t.rpm>7500?6:0;const bool high=t.rpm>ceilingRpm;
    const double err=std::isfinite(v.rpm)?std::abs(v.rpm-t.rpm):9999;Color col=high?red:armed?nearColor(err):0x5e6662;
    const unsigned period=err<=400?4:8;
    if(armed&&!high&&err>150&&d.frame%period>=period/2)col=0x343937;
    if(high&&d.frame%8>=4)col=0x6e1c21;
    c.rect(x-3,59,6,23,col);if(armed&&!high&&err<=150)c.rect(x-6,57,12,27,col,89);
    c.mask(t.gear==down.gear?art::triangle8D:art::triangle8U,x-4-shift,45,col);
    char b[]={char('0'+t.gear),0};c.text(b,x+6-shift,53,11,col);
  }
  if(std::isfinite(v.rpm)){
    const int x=jsRound(laneX(v.rpm));
    for(int i=96;i<x;++i){const double p=double(i+.5-96)/(x-96);
      const Color g=Color(jsRound(34+55*p)<<16|jsRound(37+60*p)<<8|jsRound(36+57*p));c.rect(i,73,1,9,g);}
    c.rect(x-3,55,7,31,cyan,85);c.rect(x-1,54,3,33,v.rpm>=ceilingRpm?red:cyan);
  }
}
inline void chip(Canvas& c,int x,Target t,bool down,const Screen& d){
  const auto& v=d.view;const bool armed=v.clutch==1;Color ink=dim;char value[14]="----";
  if(!t.gear||!std::isfinite(v.rpm))c.mask(art::chip1,x,99,line);
  else {
    const double e=std::abs(v.rpm-t.rpm);const bool high=t.rpm>ceilingRpm;Color col=high?red:nearColor(e);
    bool solid=(armed||high)&&col!=purple;const unsigned period=e<=400?4:8;
    if(armed&&!high&&e>150&&d.frame%period>=period/2)solid=false;
    if(high&&armed&&d.frame%8>=4)col=0x7e2026;
    if(solid){c.mask(art::chipFill,x,99,col);ink=high?white:bg;}
    else {c.mask(armed?art::chip2:art::chip1,x,99,armed?col:0x313633);ink=armed?col:cyan;}
    if(high)std::snprintf(value,sizeof(value),"HIGH");else std::snprintf(value,sizeof(value),"%d",jsRound(t.rpm));
  }
  c.mask(down?art::triangle10D:art::triangle10U,x+8,109,ink);
  if(t.gear){char g[]={char('0'+t.gear),0};c.text(g,x+21,120,16,ink);}c.text(value,x+102,121,18,ink,Right);
}
inline char gearChar(int n){return n?char('0'+n):'N';}
inline void overlay(Canvas& c,const Screen& d){
  const auto& u=d.overlay;const auto& r=u.rec;const int f=int(std::max<Time>(0,d.now-u.at)/50);
  const int first[]={art::pK0,art::pT0,art::pR0,art::pL0,art::pM0,art::pX0};
  int k=0;
  switch(r.rank){
    case Rank::Perfect:k=std::min(7,f);break;
    case Rank::Great:case Rank::Good:k=std::min(4,f);break;
    case Rank::Miss:k=std::min(8,f);break;
    case Rank::OverRev:k=f<2?f:(f>>2)%2?3:2;break;
    case Rank::NoScore:k=std::min(1,f);break;
  }
  c.panel(first[int(r.rank)]+k,90,46);char b[96];
  if(r.rank==Rank::NoScore){c.text(reasonName(r.reason),205,100,13,white,Center);
    std::snprintf(b,sizeof(b),"%c›%c  ·  not scored",gearChar(r.from),r.to?gearChar(r.to):'?');c.text(b,205,120,11,dim,Center);return;}
  if(r.rank==Rank::OverRev){std::snprintf(b,sizeof(b),"▼%d TARGET %d > 7000",r.to,jsRound(r.targetLock));c.text(b,205,103,13,white,Center);}
  else{
    std::snprintf(b,sizeof(b),"SYNC %d%%",r.sync);c.text(b,99,104,15,white);
    const int e=jsRound(r.gap);std::snprintf(b,sizeof(b),"%s%d %s",e>=0?"+":"−",std::abs(e),e>=0?"HI":"LO");
    c.text(b,311,104,15,std::abs(e)<=120?green:e>=0?amber:blue,Right);}
  std::snprintf(b,sizeof(b),"%c›%d",gearChar(r.from),r.to);c.text(b,99,123,13,grey);
  const double age=double(d.now-u.sealedAt)/50.;
  const bool fly=r.sealed&&u.sealedAt!=missingTime&&r.points>0&&age<7;
  if(r.points)std::snprintf(b,sizeof(b),"+%d",r.points);else std::snprintf(b,sizeof(b),"%s",r.rank==Rank::Miss||r.rank==Rank::OverRev?"COMBO BREAK":"+0");
  if(!fly)c.text(b,268,123,13,!r.sealed?dim:r.points?yellow:purple,Right);
  if(r.points&&r.mult>1){char m[12];std::snprintf(m,sizeof(m),"×%d",r.mult);c.text(m,272,123,11,r.sealed?yellow:dim);}
  if(r.sealed)c.mask(art::seal,306,119,yellow);else c.spinner(306,119,f);
  if(fly)c.flyingPoints(r.points,age,b);
}
inline void footer(Canvas& c,const Screen& d,Target down){
  const auto& v=d.view;const auto& s=d.session;char b[96];c.rect(0,132,320,1,line);
  if(v.link==Link::Lost||v.link==Link::Stale||v.link==Link::Wait){
    const bool lost=v.link==Link::Lost;c.rect(0,133,320,20,lost?0x270a0c:0x282100);
    c.text(lost?"NO LINK · nothing is scored":v.link==Link::Wait?"WAITING FOR GATEWAY":"DATA STALE · shifts not scored",160,147,12,lost?red:amber,Center);return;}
  if(v.clutch==1&&down.rpm>ceilingRpm){c.rect(0,133,320,20,(d.frame>>1)%2?red:0x421014);
    std::snprintf(b,sizeof(b),"OVER-REV  ▼%d = %d RPM  · NO SHIFT",down.gear,jsRound(down.rpm));c.text(b,160,148,13,white,Center);return;}
  if(s.total){const auto& n=s.history[(s.total-1)%historySize];const char* name=rankName(n.rank);
    c.text("LAST",4,147,9,dim);c.text(name,30,147,12,rankColor(n.rank));
    if(n.rank!=Rank::NoScore&&n.rank!=Rank::OverRev)std::snprintf(b,sizeof(b),"%c›%c  %d%%",gearChar(n.from),n.to?gearChar(n.to):'?',n.sync);
    else std::snprintf(b,sizeof(b),"%c›%c",gearChar(n.from),n.to?gearChar(n.to):'?');
    c.text(b,36+c.measure(name,12),147,11,grey);}
  else c.text("BLIP THE DOWNSHIFTS · EASE THE UPSHIFTS",4,147,10,dim);
  Color temp=0;
  if(v.oil<60){std::snprintf(b,sizeof(b),"OIL %d° COLD",jsRound(v.oil));temp=amber;}
  else if(v.oil>125||v.cool>105){const bool oil=v.oil>125;std::snprintf(b,sizeof(b),"%s %d° HOT",oil?"OIL":"COOL",jsRound(oil?v.oil:v.cool));temp=red;}
  if(temp){const double w=c.measure(b,10)+10;c.rounded(316-w,137,w,13,3,temp);c.text(b,316-w/2,147,10,bg,Center);}
  else if(s.shifts){std::snprintf(b,sizeof(b),"AVG %d%% · %d%s · BEST ×%d",jsRound(double(s.syncSum)/s.shifts),s.shifts,s.shifts>=65535?"+":"",std::min(8,s.best));c.text(b,316,147,10,grey,Right);}
}
inline void history(Canvas& c,const Session& s){
  for(int i=0;i<8;++i){int x=1+i*40;
    if(s.total<uint64_t(8-i)){c.mask(art::histEmpty,x,155,0x1b1d1c);continue;}
    const auto& n=s.history[(s.total-8+i)%historySize];
    c.mask(art::histFull,x,155,n.rank==Rank::NoScore?0x2d312f:rankColor(n.rank));
    if(n.rank==Rank::Perfect)c.mask(art::histBolt,x+2,157,bg);
    char b[16];std::snprintf(b,sizeof(b),"%c›%c",gearChar(n.from),n.to?gearChar(n.to):'?');
    c.text(b,x+21,166,10,n.rank==Rank::OverRev?white:n.rank==Rank::NoScore?grey:bg,Center);
    if(i==7)c.mask(art::histLast,x,155,white);
  }
}
inline void render(uint16_t* framebuffer,const Screen& d){
  Canvas c(framebuffer);const auto& v=d.view;Target down,up;
  if(v.ref&&v.speed>=5&&!v.reverse){
    if(v.ref>1)down={v.ref-1,target(v.speed,v.ref-1)};
    if(v.ref<6)up={v.ref+1,target(v.speed,v.ref+1)};
  }
  c.rect(0,0,320,170,bg);top(c,d);left(c,v);heading(c,d,down.rpm>ceilingRpm);
  if(d.overlay.active)overlay(c,d);else{lane(c,d,down,up);chip(c,92,down,true,d);chip(c,208,up,false,d);}
  footer(c,d,down);history(c,d.session);
}
}
