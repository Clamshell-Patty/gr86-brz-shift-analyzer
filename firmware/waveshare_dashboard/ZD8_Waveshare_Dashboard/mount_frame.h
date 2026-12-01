#pragma once
#include <math.h>
namespace zd8 {
struct MountFrame {
  float up[3]{0,1,0},forward[3]{0,0,-1},right[3]{1,0,0};bool valid=false;
  static float dot(const float *a,const float *b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
  static bool unit(float *a){float n=sqrtf(dot(a,a));if(!isfinite(n)||n<.2f)return false;for(int i=0;i<3;++i)a[i]/=n;return true;}
  bool calibrate(const float *gravity) {
    MountFrame candidate;for(int i=0;i<3;++i)candidate.up[i]=gravity[i];
    if(!unit(candidate.up))return false;
    const float away[3]={0,0,-1};float projection=dot(away,candidate.up);
    for(int i=0;i<3;++i)candidate.forward[i]=away[i]-projection*candidate.up[i];
    if(!unit(candidate.forward))return false;
    auto *f=candidate.forward,*u=candidate.up,*r=candidate.right;
    r[0]=f[1]*u[2]-f[2]*u[1];r[1]=f[2]*u[0]-f[0]*u[2];r[2]=f[0]*u[1]-f[1]*u[0];
    candidate.valid=true;*this=candidate;return true;
  }
  // Inputs are in screen coordinates: right, top, out of glass. Physical IMU
  // chip axes must first be mapped to those coordinates using verified board data.
  float longitudinal(const float *acc)const{return valid?dot(acc,forward):NAN;}
  float lateral(const float *acc)const{return valid?dot(acc,right):NAN;}
};
}
