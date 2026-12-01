#pragma once
#include "polaris_glyphs.h"
namespace zd8 { namespace instruments {
// Scanline convex quad for the designer's scalable strokes; no framebuffer allocation.
template<class C> void quad(C &c,const double *x,const double *y,uint16_t color) {
 int lo=448,hi=0;for(int i=0;i<4;++i){lo=std::min(lo,int(floor(y[i])));hi=std::max(hi,int(ceil(y[i])));}
 for(int py=std::max(0,lo);py<=std::min(447,hi);++py){double cuts[4];int n=0;
  for(int i=0;i<4;++i){int j=(i+1)%4;if((y[i]<=py+.5&&y[j]>py+.5)||(y[j]<=py+.5&&y[i]>py+.5))cuts[n++]=x[i]+(py+.5-y[i])*(x[j]-x[i])/(y[j]-y[i]);}
  if(n>=2){int a=int(ceil(std::min(cuts[0],cuts[1]))),b=int(floor(std::max(cuts[0],cuts[1])));a=std::max(0,a);b=std::min(367,b);if(b>=a)c.fillRect(a,py,b-a+1,1,color);}
 }
}
template<class C> void block(C &c,const char *s,int cx,int y,int height,uint16_t color=white,int maxwidth=340){
 int advance=0;for(const char *p=s;*p;++p)advance+=*p=='.'?34:74;
 double scale=height/116.0;scale=std::min(scale,maxwidth/double(advance+16));double origin=cx-(advance-14)*scale/2;
 for(;*s;++s){unsigned count=0;auto strokes=glyph(*s,count);
  for(unsigned i=0;i<count;++i){auto a=strokes[i];double dx=a.xx-a.x,dy=a.yy-a.y,len=hypot(dx,dy);if(!len)continue;
   double nx=-dy/len*8,ny=dx/len*8;
   double sx=nx,sy=ny,ex=nx,ey=ny;
   // Miter neighbouring path strokes so corners meet without bitmap-like notches.
   for(unsigned k=0;k<count;++k){if(k==i)continue;auto b=strokes[k];double bx=b.xx-b.x,by=b.yy-b.y,bl=hypot(bx,by);if(!bl)continue;
    double qx=-by/bl*8,qy=bx/bl*8,den=1+(nx*qx+ny*qy)/64;if(den<.42)continue;
    if(b.xx==a.x&&b.yy==a.y){sx=(nx+qx)/den;sy=(ny+qy)/den;}
    if(b.x==a.xx&&b.y==a.yy){ex=(nx+qx)/den;ey=(ny+qy)/den;}
   }
   double xx[]={a.x+sx,a.xx+ex,a.xx-ex,a.x-sx},yy[]={a.y+sy,a.yy+ey,a.yy-ey,a.y-sy};
   for(int j=0;j<4;++j){xx[j]=origin+(xx[j]-.1228*(yy[j]-50))*scale;yy[j]=y+(yy[j]+8)*scale;}
   quad(c,xx,yy,color);
  }origin+=(*s=='.'?34:74)*scale;
 }
}
template<class C> void value(C &c,double n,int x,int y,int height,uint16_t color=white,int width=330,bool decimal=false){char b[24]="--";if(isfinite(n))snprintf(b,sizeof(b),decimal?"%.1f":"%.0f",n);block(c,b,x,y,height,color,width);}
template<class C> void card(C &c,int x,int y,int w,int h,uint16_t fill=0x0861){
 for(int row=0;row<h;++row)c.fillRect(x,y+row,w-(row<14?14-row:0),1,fill);line(c,x,y,x+w-15,y,0x2965);line(c,x+w-15,y,x+w-1,y+14,0x2965);line(c,x+w-1,y+14,x+w-1,y+h-1,0x2965);line(c,x,y,x,y+h-1,0x2965);line(c,x,y+h-1,x+w-1,y+h-1,0x2965);
}
template<class C> void chrome(C &c,const pages::View &v,const touchui::State &ui){
 c.fillScreen(0);if(ui.screen!=touchui::Screen::Info)arrow(c);
 const char *title=ui.screen==touchui::Screen::Info?touchui::kNames[ui.page]:ui.screen==touchui::Screen::Settings?"SETTINGS":ui.screen==touchui::Screen::Brightness?"BRIGHTNESS":ui.screen==touchui::Screen::Pages?"HOME / PAGES":ui.screen==touchui::Screen::Check?"SELF CHECK":ui.screen==touchui::Screen::Calibrate?"MOUNT / GYRO":ui.screen==touchui::Screen::Audio?"AUDIO":"CONNECTIONS";
 text(c,title,ui.screen==touchui::Screen::Info?110:190,12,2,white);
 if(ui.screen==touchui::Screen::Info){const char *status=v.rows[0].value[1];text(c,status,290,17,1,!strcmp(status,"LIVE")?green:yellow);for(int i=0;i<int(touchui::kPages);++i)c.fillRect(363,171+i*17,3,i==ui.page?14:4,i==ui.page?yellow:0x2965);}
 for(int x=12;x<354;x+=8)line(c,x,36,x+3,36,0x2965);
 text(c,pages::kVersion,38,438,1,grey);
}
template<class C> void rpmstrip(C &c,double rpm,int y,bool labels=false){
 for(int i=0;i<15;++i){int x=12+i*23;auto col=i>=14?red:i>=12?yellow:white;
  if(isfinite(rpm)&&rpm>i*500)c.fillRect(x,y,21,6,col);
  else {auto edge=i>=14?uint16_t(0x5883):uint16_t(0x2965);line(c,x,y,x+20,y,edge);line(c,x,y+5,x+20,y+5,edge);line(c,x,y,x,y+5,edge);line(c,x+20,y,x+20,y+5,edge);}
 }
 if(labels)for(int k=1;k<=7;++k){char n[2]={char('0'+k),0};text(c,n,12+k*46-1,y+9,1,grey);}
}
inline const char *band(double v,int kind){if(!isfinite(v))return "NO DATA";if(kind==3)return v<5?"LOW":v<10?"RESERVE":"OK";auto col=temperature(v,kind);return col==blue?"COLD":col==green?"OK":col==yellow?"WARM":"HOT";}
}}
