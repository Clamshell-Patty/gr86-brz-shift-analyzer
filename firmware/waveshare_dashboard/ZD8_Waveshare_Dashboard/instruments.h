#pragma once
#include "waveshare_pages.h"
#include <algorithm>
namespace zd8 { namespace instruments {
constexpr uint16_t white=0xffff,cyan=0x7ebf,green=0x3ef0,blue=0x7ebf,yellow=0xfea0,red=0xc987,grey=0x8c72;
inline double downshift(const pages::View &v) {
  const double ratio[]={0,3.626,2.189,1.541,1.213,1.000,.767};
  if(v.gear<2 || v.gear>6 || !isfinite(v.speed) || v.speed<0) return NAN;
  return v.speed/3.6*60/(3.141592653589793*(18*.0254+2*.215*.40))*4.1*ratio[v.gear-1];
}
inline uint16_t temperature(double n,int type) {
  if(!isfinite(n)) return grey;
  const double cold[]={80,80,10},warm[]={120,105,50},hot[]={130,115,65};
  return n<cold[type] ? blue : n< warm[type] ? green : n<hot[type] ? yellow : red;
}
template<class C> void text(C &c,const char *s,int x,int y,int size,uint16_t col=white) {pages::text(c,s,x,y,size,350,col);}
template<class C> void dot(C &c,int x,int y,uint16_t col) {if(x>=0 && x<368 && y>=0 && y<448)c.fillRect(x,y,1,1,col);}
template<class C> void line(C &c,int x,int y,int xx,int yy,uint16_t col) {int n=abs(xx-x)>abs(yy-y)?abs(xx-x):abs(yy-y);for(int i=0;i<=n;++i)dot(c,x+(xx-x)*i/(n?n:1),y+(yy-y)*i/(n?n:1),col);}
template<class C> void ring(C &c,int x,int y,int radius,uint16_t col) {for(int a=0;a<360;++a)dot(c,x+int(radius*cos(a*.0174533)),y+int(radius*sin(a*.0174533)),col);}
template<class C> void number(C &c,double n,int x,int y,int size,uint16_t col=white) {char b[24]="--";if(isfinite(n))snprintf(b,sizeof(b),"%.0f",n);text(c,b,x,y,size,col);}
template<class C> void arrow(C &c) {line(c,28,27,12,27,yellow);line(c,12,27,18,21,yellow);line(c,12,27,18,33,yellow);line(c,28,27,28,16,yellow);line(c,28,16,12,16,yellow);}
}}
#include "polaris_draw.h"
namespace zd8 { namespace instruments {
template<class C> bool paint(C &c,const pages::View &v,const touchui::State &ui) {
 using namespace touchui;
 chrome(c,v,ui);
 if(ui.align_step){
  const int target=ui.align_step==1?88:ui.align_step==2?368:224;
  text(c,ui.align_step==3?"Tap center to verify":"Tap the crosshair",184,154,2,white);
  text(c,"Swipe right to cancel",184,183,1,grey);
  ring(c,184,target,16,yellow);line(c,162,target,206,target,yellow);line(c,184,target-22,184,target+22,yellow);
  return true;
 }
 if(ui.screen!=Screen::Info){
  if(ui.screen==Screen::Pages){
   for(unsigned i=0;i<kPages;++i){int y=48+int(i)*47;card(c,12,y,344,42);text(c,kNames[i],97,y+10,2);text(c,(ui.settings.enabled&(1u<<i))?"SHOWN":"HIDDEN",95,y+32,1,yellow);text(c,ui.settings.home==i?"HOME":"Set home",270,y+18,2,ui.settings.home==i?yellow:grey);}return true;
  }
  if(ui.screen==Screen::Brightness){
   value(c,ui.settings.brightness*100/255.0,184,60,100);text(c,"PERCENT",184,166,2,grey);
   c.fillRect(24,218,320,10,0x2965);int w=(ui.settings.brightness-16)*320/239;c.fillRect(24,218,w,10,yellow);c.fillRect(20+w,207,8,32,white);
   text(c,"DRAG TO ADJUST",184,268,2,grey);card(c,12,330,344,72);text(c,v.rows[4].value[0],184,354,2,green);return true;
  }
  if(ui.screen==Screen::Audio){
   const char *names[]={"VOLUME / MUTE AT 0","DOWNSHIFT RPM","SHIFT UP RPM","RPM WARNING","TEST / G VOICE"};
   const int values[]={ui.settings.volume,ui.settings.down_rpm,ui.settings.up_rpm,ui.settings.warn_rpm};
   const int ys[]={44,124,216,296,368};
   for(int i=0;i<5;++i){card(c,12,ys[i],344,64);text(c,names[i],184,ys[i]+7,1,grey);
    if(i<4){number(c,values[i],184,ys[i]+28,3);text(c,"-",44,ys[i]+28,3,yellow);text(c,"+",324,ys[i]+28,3,yellow);}
    else{text(c,"PLAY TEST",96,ys[i]+30,2,yellow);text(c,ui.settings.g_voice?"G ON":"G OFF",272,ys[i]+30,2,yellow);}
   }return true;
  }
  if(ui.screen==Screen::Settings){const char *labels[]={"DISPLAY","HOME / PAGES","SELF CHECK","MOUNT / GYRO","CONNECTIONS","AUDIO WARNINGS"};const char *sub[]={"Brightness","Choose home / visible pages","Hardware / touch diagnostics","Parked mount level + gyro","ESP-NOW / WLAN / Bluetooth","Volume / RPM thresholds / test"};
   for(int i=0;i<6;++i){int y=44+i*64;card(c,12,y,344,56);text(c,labels[i],166,y+9,2);text(c,sub[i],166,y+35,1,grey);text(c,">",340,y+20,2,yellow);}return true;
  }
  // Keep the existing state model and hit zones, display its live values in station cards.
  for(int i=1;i<=5;++i){int y=44+(i-1)*78;card(c,12,y,344,70);auto &r=v.rows[i];
   for(unsigned j=0;j<r.columns;++j){int width=328/r.columns,x=20+int(j)*width+width/2;
    pages::text(c,r.label[j],x,y+9,1,width,grey);pages::text(c,r.value[j],x,y+31,2,width,ui.screen==Screen::Calibrate?yellow:white);}
  }return true;
 }
 if(ui.page==7){
  using recorder::Phase;
  const auto &s=v.record;
  const bool active=s.phase==Phase::Recording;
  const char *status=s.phase==Phase::Opening?"OPENING CARD":s.phase==Phase::Saving?"SAVING":s.message;
  text(c,status,184,54,2,s.phase==Phase::Error?red:active?green:white);
  char detail[64];
  if(active || s.phase==Phase::Saved || s.phase==Phase::Saving){
   snprintf(detail,sizeof(detail),"R%07lX.ZD8   FLAGS %lu",(unsigned long)s.file_id,(unsigned long)s.flags);
   text(c,detail,184,88,2,white);
  }
  const char *labels[]={"Start Record","Stop Record","Add Event (flag)"};
  for(int i=0;i<3;++i){
   const bool enabled=i==0?!recorder::busy(s.phase):active;
   int y=button_top(i); card(c,12,y,344,68);
   text(c,labels[i],184,y+23,3,enabled?(i==2?yellow:white):grey);
  }
  text(c,v.imu_live?"IMU LIVE":"IMU NO DATA",184,368,2,v.imu_live?green:yellow);
  snprintf(detail,sizeof(detail),"SD drops: %lu pkt / %lu IMU / %lu flag",
           (unsigned long)s.lost_packets,(unsigned long)s.lost_imu,(unsigned long)s.lost_flags);
  text(c,detail,184,397,1,(s.lost_packets||s.lost_imu||s.lost_flags)?yellow:grey);
  snprintf(detail,sizeof(detail),"Radio sequence gaps since boot: %lu",(unsigned long)v.link_gaps);
  text(c,detail,184,414,1,grey);
  return true;
 }
 if(ui.page==0){
  card(c,12,48,248,110);card(c,268,48,88,110);text(c,"SPEED km/h",136,57,1,grey);value(c,v.speed,136,76,78,white,224);
  text(c,"GEAR",312,57,1,grey);block(c,v.gear_text,312,78,75,v.gear==-1?blue:white,70);
  text(c,"RPM",44,178,1,grey);value(c,v.rpm,224,164,45,white,210);rpmstrip(c,v.rpm,219,true);
  const double vals[]={v.oil,v.coolant,v.air,v.fuel};const char *names[]={"OIL C","WATER C","INTAKE C","FUEL L*"};
  for(int i=0;i<4;++i){int x=12+(i%2)*176,y=240+(i/2)*70;card(c,x,y,168,62);text(c,names[i],x+84,y+7,1,grey);value(c,vals[i],x+84,y+23,28,white,148,i==3);auto col=i==3?(!isfinite(vals[i])?grey:vals[i]<5?red:vals[i]<10?yellow:green):temperature(vals[i],i);c.fillRect(x+1,y+59,166,2,col);}
  const double pedals[]={v.clutch<0?NAN:double(v.clutch*100),isfinite(v.brake)?v.brake/3.264:NAN,v.throttle};const char *labels[]={"CLUTCH","BRAKE","ACCEL"};const uint16_t colors[]={white,red,green};
  for(int i=0;i<3;++i){int x=12+i*117;text(c,labels[i],x+53,391,1,grey);c.fillRect(x,409,108,8,0x2965);if(isfinite(pedals[i]))c.fillRect(x,409,int(fmin(100,pedals[i])*1.08),8,colors[i]);}return true;
 }
 if(ui.page==1) {
  
  block(c,v.gear_text,196,52,260,v.gear==-1?blue:white,230);
  const char *tape[]={"R","","1","2","3","4","5","6"};for(int i=0;i<8;++i)text(c,tape[i],30,64+i*29,2,i==v.gear+1?yellow:grey);
  const double target=downshift(v);if(isfinite(target)&&target>6500)c.fillRect(25,328,318,62,red);
  value(c,v.rpm,184,334,56);text(c,"RPM",184,399,2,grey);
  char b[40];if(isfinite(target))snprintf(b,sizeof(b),"NEXT LOWER: %.0f RPM",target);else snprintf(b,sizeof(b),"NEXT LOWER: --");text(c,b,184,428,1,grey);
 } else if(ui.page==3) {
  ring(c,184,226,128,grey);ring(c,184,226,85,grey);ring(c,184,226,43,grey);text(c,"0.5",213,211,1,grey);text(c,"1.0",256,211,1,grey);text(c,"1.5g",299,241,1,grey);line(c,56,226,312,226,grey);line(c,184,98,184,354,grey);
  text(c,"ACCEL",184,65,2,cyan);text(c,"BRAKE",184,366,2,cyan);text(c,"L",25,218,2);text(c,"R",343,218,2);
  if(v.motion) {const double magnitude=hypot(v.right,v.forward),scale=128.0/fmax(1.5,magnitude);int x=184-int(v.right*scale),y=226-int(v.forward*scale);c.fillRect(x-5,y-5,11,11,magnitude>1.5?red:yellow);}
  char stats[48]="CAN ACCEL: --";if(v.motion)snprintf(stats,sizeof(stats),"FWD %+.2fg   LAT LOAD %+.2fg",double(v.forward),double(-v.right));text(c,stats,184,398,1);text(c,"Accel UP | Brake DOWN | Load L/R",184,416,1,grey);text(c,"CAN 13B | SCALE / SIGN CANDIDATE",184,425,1,yellow);
 } else if(ui.page==2) {
  text(c,"RPM",100,48,1,grey);text(c,"GEAR",285,48,1,grey);value(c,v.rpm,105,62,50,white,190);
  
  block(c,v.gear_text,285,50,62,v.gear==-1?blue:white,90);rpmstrip(c,v.rpm,118);
  const double vals[]={v.oil,v.coolant,v.fuel,v.air};const char *names[]={"OIL C","WATER C","FUEL L*","INTAKE C"};
  for(int i=0;i<4;++i){int x=8+(i%2)*180,y=132+(i/2)*102;
   uint16_t bg=i==2?(!isfinite(vals[i])?grey:vals[i]<5?red:vals[i]<10?yellow:green):temperature(vals[i],i==3?2:i);
   card(c,x,y,172,94,bg);auto ink=bg==red?white:uint16_t(0);text(c,names[i],x+86,y+8,1,ink);
   value(c,vals[i],x+86,y+25,i==2?40:54,ink,148,i==2);text(c,band(vals[i],i==2?3:i==3?2:i),x+86,y+82,1,ink);
  }
  const double input[]={v.clutch<0?NAN:double(v.clutch),v.brake/75.0,v.throttle/100.0};
  const uint16_t colours[]={white,red,green};const char *labels[]={"CLUTCH","BRAKE","ACCEL %"};
  for(int i=0;i<3;++i){int x=8+i*120,y=336;card(c,x,y,112,94);
   int width=isfinite(input[i])?int(fmax(0,fmin(1,input[i]))*112):0;
   for(int row=0;row<94;++row){int w=std::min(width,112-(row<14?14-row:0));if(w)c.fillRect(x,y+row,w,1,colours[i]);}
   auto contents=[&](uint16_t label,uint16_t ink){text(c,labels[i],x+56,y+10,1,label);
    if(i==0){text(c,v.clutch<0?"--":v.clutch?"DISENGAGED":"ENGAGED",x+56,y+43,1,ink);text(c,v.clutch<0?"NO DATA":v.clutch?"PEDAL DOWN":"PEDAL UP",x+56,y+77,1,label);}
    else {value(c,i==1?v.brake:v.throttle,x+56,y+30,40,ink,94);text(c,i==1?"BAR EST":"PERCENT",x+56,y+77,1,label);}
   };
   contents(grey,white);if(width){c.clip_left=x;c.clip_right=x+width;contents(0,0);c.clip_left=0;c.clip_right=368;}
  }
 } else if(ui.page==4) {
  text(c,"YAW RATE  deg/s",184,52,1,grey);
  for(int a=180;a<=360;++a)dot(c,184+int(100*cos(a*.0174533)),169+int(90*sin(a*.0174533)),green);
  for(int a=180;a<=360;a+=30)line(c,184+int(91*cos(a*.0174533)),169+int(81*sin(a*.0174533)),184+int(100*cos(a*.0174533)),169+int(90*sin(a*.0174533)),green);
  text(c,"-60",66,172,1,grey);text(c,"+60",302,172,1,grey);
  if(isfinite(v.yaw)){double a=(270+fmax(-60,fmin(60,double(v.yaw)))*1.5)*.0174533;int x=184+int(95*cos(a)),y=169+int(85*sin(a));line(c,184,169,x,y,cyan);line(c,x,y,x-int(12*cos(a-.5)),y-int(12*sin(a-.5)),cyan);line(c,x,y,x-int(12*cos(a+.5)),y-int(12*sin(a+.5)),cyan);}
  number(c,v.yaw,184,177,2,cyan);
  text(c,"PITCH deg",184,210,1,grey);
  const double bank=isfinite(v.roll)?v.roll*.0174533:0;
  for(int mark=-20;isfinite(v.pitch)&&mark<=20;mark+=10){
    const double base=((isfinite(v.pitch)?v.pitch:0)-mark)*2;
    auto ladder=[&](int x1,int x2){int ax=184+int(x1*cos(bank)+base*sin(bank)),ay=255+int(base*cos(bank)-x1*sin(bank));int bx=184+int(x2*cos(bank)+base*sin(bank)),by=255+int(base*cos(bank)-x2*sin(bank));if(ay>=225&&ay<=295&&by>=225&&by<=295)line(c,ax,ay,bx,by,green);};
    if(mark<0){for(int x=-60;x<-15;x+=12)ladder(x,x+7);for(int x=15;x<60;x+=12)ladder(x,x+7);}
    else {ladder(-60,-15);ladder(15,60);}
    int yy=255+int(base*cos(bank));if(yy>=229&&yy<=290){char b[12];snprintf(b,sizeof(b),"%d",mark);text(c,b,283,yy-4,1,green);}
  }
  line(c,110,255,156,255,white);line(c,212,255,258,255,white);line(c,178,255,184,261,white);line(c,184,261,190,255,white);
  number(c,v.pitch,55,248,2,white);
  text(c,"ROLL deg",184,307,1,grey);
  for(int a=0;a<=180;++a)dot(c,184+int(95*cos(a*.0174533)),322+int(65*sin(a*.0174533)),green);
  const int marks[]={-45,-30,-15,-5,0,5,15,30,45};for(int mark:marks){double a=(90-mark*2)*.0174533;line(c,184+int(85*cos(a)),322+int(55*sin(a)),184+int(95*cos(a)),322+int(65*sin(a)),green);}
  double a=(90-fmax(-45,fmin(45,isfinite(v.roll)?double(v.roll):0))*2)*.0174533;int x=184+int(90*cos(a)),y=322+int(60*sin(a));if(isfinite(v.roll)){line(c,184,322,x,y,yellow);line(c,x,y,x-int(10*cos(a-.5)),y-int(10*sin(a-.5)),yellow);line(c,x,y,x-int(10*cos(a+.5)),y-int(10*sin(a+.5)),yellow);}
  text(c,"-45",70,335,1,grey);text(c,"+45",298,335,1,grey);number(c,v.roll,184,401,2,yellow);text(c,isfinite(v.pitch)?"APPARENT MOUNT TILT | YAW CAN":"SET LEVEL / CHECK IMU",184,425,1,yellow);
 } else if(ui.page==5) {
  text(c,"<--",74,57,3,v.left==1?green:grey);text(c,"-->",294,57,3,v.rightBlink==1?green:grey);
  // Top-down vehicle silhouette with independently reported door states.
  card(c,140,102,88,180);line(c,155,126,213,126,grey);line(c,155,246,213,246,grey);
  for(int i=0;i<2;++i){int state=i?v.passenger:v.driver,x=i?231:137;uint16_t col=state<0?grey:state?yellow:green;
   line(c,x,161,x+(state==1?(i?30:-30):0),207,col);text(c,state<0?"--":state?"OPEN":"CLOSED",i?285:80,220,1,col);}
  text(c,"DOORS",184,259,1,grey);
  const double vals[]={v.clutch<0?NAN:double(v.clutch*100),isfinite(v.brake)?v.brake/3.264:NAN,v.throttle};
  const char *labels[]={"CLUTCH","BRAKE EST %","ACCEL %"};const uint16_t cols[]={white,red,green};
  for(int i=0;i<3;++i){int x=12+i*117;card(c,x,302,109,117);text(c,labels[i],x+54,314,1,grey);value(c,vals[i],x+54,340,40,white,92);c.fillRect(x+8,400,93,7,0x2965);if(isfinite(vals[i]))c.fillRect(x+8,400,int(fmax(0,fmin(100,vals[i]))*.93),7,cols[i]);}
  text(c,"Clutch is a switch | -- no data",184,425,1,grey);

 } else {
  const char *names[]={"STEER deg","PARK BRAKE","HIGH BEAM","BRAKE SW","AC CLUTCH","AC REQUEST","FAN","UNLOCK BITS","TURN MODE","FUEL RAW","ALT SPEED raw","REV DUP","BRAKE DUP","DR DOOR DUP","PASS DOOR DUP","BEAM DUP","PEAK km/h","PEAK RPM"};
  for(int i=0;i<18;++i){int x=8+(i%2)*184,y=54+(i/2)*40;char value[24]="--";
    if(isfinite(v.extra[i]))snprintf(value,sizeof(value),i==0||i==10?"%.1f":"%.0f",v.extra[i]);
    text(c,names[i],x+84,y,1,grey);text(c,value,x+84,y+13,2,white);
  }
  text(c,"Candidate bits | -- missing/stale",184,425,1,yellow);
 }
 return true;
}
}} // namespace
