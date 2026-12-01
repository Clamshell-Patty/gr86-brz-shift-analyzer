#pragma once
#include <Arduino_GFX_Library.h>
#include <esp_heap_caps.h>
class ScreenCanvas: public Arduino_GFX {
 uint16_t *pixels=nullptr;
public:
 int clip_left=0,clip_right=368;
 ScreenCanvas():Arduino_GFX(368,448){}
 bool begin(int32_t=GFX_NOT_DEFINED) override {
  pixels=(uint16_t*)heap_caps_malloc(368*448*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  setTextWrap(false);return pixels!=nullptr;
 }
 uint16_t *getFramebuffer(){return pixels;}
 void writePixelPreclipped(int16_t x,int16_t y,uint16_t color) override {if(x>=clip_left&&x<clip_right)pixels[y*368+x]=color;}
 void writeFillRectPreclipped(int16_t x,int16_t y,int16_t w,int16_t h,uint16_t color) override {
  int left=std::max(int(x),clip_left),right=std::min(int(x+w),clip_right);
  for(int row=y;row<y+h;++row)for(int col=left;col<right;++col)pixels[row*368+col]=color;
 }
};
