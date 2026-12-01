#pragma once
// Polaris original logo paths, scaled from its viewBox. No external assets.
static void draw_startup(ScreenCanvas &c,uint32_t now,bool live,uint32_t release){
 using namespace instruments;
 c.fillScreen(0);
 for(int y=60;y<270;y+=12)for(int x=16;x<360;x+=12)dot(c,x,y,0x2965);
 text(c,"SYSTEM / INITIALIZING",184,20,1,grey);
 const double x0[]={183.5,295,557.4,375.4,264,446},y0[]={57,57,511.8,827,827,511.8};
 const double x1[]={401,512.5,644.5,533},y1[]={57,57,286,286};
 const double x2[]={239,350.5,295,183.5},y2[]={870,870,966,966};
 for(int shape=0;shape<3;++shape){const double *xx=shape==0?x0:shape==1?x1:x2,*yy=shape==0?y0:shape==1?y1:y2;int n=shape?4:6;
  double x[6],y[6],t=fmax(0,fmin(1,(double(now)-(shape==2?950:250))/650));
  for(int i=0;i<n;++i){x[i]=135+(xx[i]+98-230)*.175;y[i]=65+(yy[i]+.5-20)*.175-(shape==2?60*(1-t)*(1-t):0);}
  if(t==0)continue;
  if(t<1){for(int i=0;i<int(n*t);++i)line(c,int(x[i]),int(y[i]),int(x[(i+1)%n]),int(y[(i+1)%n]),shape==2?yellow:white);continue;}
  for(int row=40;row<242;++row){double cuts[6];int k=0;for(int i=0;i<n;++i){int j=(i+1)%n;if((y[i]<=row+.5&&y[j]>row+.5)||(y[j]<=row+.5&&y[i]>row+.5))cuts[k++]=x[i]+(row+.5-y[i])*(x[j]-x[i])/(y[j]-y[i]);}std::sort(cuts,cuts+k);for(int i=0;i+1<k;i+=2)c.fillRect(int(cuts[i]),row,int(cuts[i+1]-cuts[i])+1,1,shape==2?yellow:white);}
 }
 if(now>1150)text(c,"P O L A R I S",184,255,2,white);
 const char *names[]={"PANEL","TOUCH","SETTINGS","IMU","ESP-NOW","TELEMETRY"};
 const bool checks[]={hardware.panel,hardware.touch,hardware.storage,hardware.imu,ready,live};
 for(int i=0;i<6;++i){text(c,names[i],88,300+i*18,1,grey);text(c,checks[i]?"OK":i==5?"WAITING":"UNAVAILABLE",273,300+i*18,1,checks[i]?green:yellow);c.fillRect(14+i*57,414,51,5,checks[i]?yellow:0x2965);}
 text(c,pages::kVersion,40,438,1,grey);text(c,live?"READY":"TAP TO CONTINUE OFFLINE",220,438,1,yellow);
 if(release){int half=int(fmin(1,double(elapsed(now,release))/420)*224);c.fillRect(0,224-half,368,half*2,0);line(c,0,224-half,367,224-half,yellow);}
}
