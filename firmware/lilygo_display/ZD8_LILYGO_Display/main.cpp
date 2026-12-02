// ZD8 LILYGO display v0.5.1, 2026-12-02, tach page (LCD start page and phone Tach tab) with Welcome and Wake animations; v0.5.1 lets the phone page show the Tach tab frame. Standard 1.9-inch LILYGO T-Display-S3.
#include <Arduino.h>
#include <WiFi.h>
#include <esp_timer.h>
#include <esp_arduino_version.h>
#include <esp_heap_caps.h>
#include <TFT_eSPI.h>
#if ESP_ARDUINO_VERSION_MAJOR >= 4
#include "broadcast_receiver_psa.h"
#else
#include "broadcast_crypto.h"
#endif
#include "radio_link.h"
#include "raijin_input.h"
#include "raijin_playback.h"
#include "raijin_render.h"
#include "lilygo_pages.h"
#include "lilygo_replay.h"
#include "remote_server.h"
#include "tach_lcd.h"
#if !defined(CONFIG_IDF_TARGET_ESP32S3) || !defined(USER_SETUP_ID) || USER_SETUP_ID != 206
#error "Select LilyGo T-Display-S3 and TFT_eSPI Setup206 (ST7789 parallel LCD)."
#endif
#if !ARDUINO_USB_CDC_ON_BOOT || !ARDUINO_USB_MODE
#error "Select Hardware CDC and JTAG and enable USB CDC On Boot."
#endif

namespace {
using raijin::Time;
Time clockMs(){return esp_timer_get_time()/1000;}
TFT_eSPI display;
uint16_t* framebuffer=nullptr;
raijin::Model model;
raijin::Receiver receiver;
raijin::Playback playback;
tach::Tach tachPage;
zd8::broadcast::Cipher cipher;
struct Incoming {Time rx;uint16_t size;uint8_t bytes[zd8::broadcast::kMax];};
struct UsbLine {uint16_t size;char text[520];};
QueueHandle_t incoming=nullptr,usb=nullptr;
portMUX_TYPE rxLock=portMUX_INITIALIZER_UNLOCKED;
uint32_t drops=0,wrongPeer=0,wrongLength=0,malformed=0,authFail=0,usbDrops=0,consumedDrops=0,packets=0,frames=0,lateDraws=0;
uint64_t boot=0;
bool ready=false,joinScreen=false;
lilygo::Status state;
lilygo::ReplayLines lines;
lilygo::UsbReplay replay;
uint8_t backlight=0;
portMUX_TYPE backlightLock=portMUX_INITIALIZER_UNLOCKED;
uint32_t usbErrors=0;
Time nextFrame=0,modeAt=0,lastReport=0,heldSince=-1,nextSince=-1;
bool switched=false,advanced=false;
UsbLine writing{};size_t written=0;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onReceive(const esp_now_recv_info_t* info,const uint8_t* bytes,int size){
  const uint8_t* mac=info?info->src_addr:nullptr;
#else
void onReceive(const uint8_t* mac,const uint8_t* bytes,int size){
#endif
  if(!mac||memcmp(mac,kGatewayMac,6)){portENTER_CRITICAL(&rxLock);++wrongPeer;portEXIT_CRITICAL(&rxLock);return;}
  if(!bytes||size<int(zd8::broadcast::kMin)||size>int(zd8::broadcast::kMax)){
    portENTER_CRITICAL(&rxLock);++wrongLength;portEXIT_CRITICAL(&rxLock);return;
  }
  Incoming item{};item.rx=clockMs();item.size=uint16_t(size);memcpy(item.bytes,bytes,size);
  if(xQueueSend(incoming,&item,0)!=pdTRUE){portENTER_CRITICAL(&rxLock);++drops;portEXIT_CRITICAL(&rxLock);}
}
void queueLine(const UsbLine& l){if(usb&&Serial&&xQueueSend(usb,&l,0)!=pdTRUE)++usbDrops;}
void pumpUsb(){
  if(!usb)return;
  if(!Serial){writing.size=0;written=0;xQueueReset(usb);return;}
  if(!writing.size){if(xQueueReceive(usb,&writing,0)!=pdTRUE)return;written=0;}
  const int room=Serial.availableForWrite();if(room<=0)return;
  const size_t n=std::min<size_t>(room,writing.size-written);
  written+=Serial.write(reinterpret_cast<const uint8_t*>(writing.text)+written,n);
  if(written==writing.size)writing.size=0;
}
void receive(){
  Incoming item{};
  for(int n=0;n<32&&incoming&&xQueueReceive(incoming,&item,0)==pdTRUE;++n){
    if(state.source!=lilygo::Source::Gateway||item.rx<modeAt)continue;
    uint8_t data[zd8::kMaxPacket];
    const size_t bytes=cipher.open(item.bytes,item.size,data,sizeof(data));
    if(!bytes){++authFail;continue;}
    zd8::Packet p{};if(!zd8::decode(data,bytes,p)){++malformed;continue;}
    portENTER_CRITICAL(&rxLock);const uint32_t lost=drops;portEXIT_CRITICAL(&rxLock);
    if(!receiver.accept(model,p,item.rx,lost!=consumedDrops))continue;
    consumedDrops=lost;++packets;frames+=p.count;
    if(Serial){
      UsbLine l{};l.text[0]='P';l.text[1]=' ';constexpr char hex[]="0123456789abcdef";
      for(size_t i=0;i<bytes;++i){l.text[2+2*i]=hex[data[i]>>4];l.text[3+2*i]=hex[data[i]&15];}
      l.text[2+bytes*2]='\n';l.size=uint16_t(3+bytes*2);queueLine(l);
    }
  }
}
// Tach inputs from the display's view. Ignition = car data within the last 3 s (live, loss or stale).
// Gear rules: blank when unknown, while the clutch holds the previous gear, and in
// neutral above 1 km/h; P is not decoded yet. Missing values stay NaN and are not drawn.
tach::Input tachInput(const raijin::View& v) {
  tach::Input in;
  in.on=v.link==raijin::Link::Live||v.link==raijin::Link::Loss||v.link==raijin::Link::Stale;
  in.rpm=std::isfinite(v.rpm)?float(v.rpm/1000.0):NAN;
  in.speed=std::isfinite(v.speed)?float(v.speed):NAN;
  in.clutch=v.clutch;
  in.oilC=std::isfinite(v.oil)?float(v.oil):NAN;
  char g=v.gear;
  if(g=='-'||v.dim||(g=='N'&&std::isfinite(v.speed)&&v.speed>=1.0))g=0;
  in.gear=g;
  return in;
}
void* tachAlloc(size_t n){
  void* p=heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  return p?p:heap_caps_malloc(n,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
}

void selectSource(lilygo::Source source,Time now) {
  state.source=source;
  modeAt=nextFrame=now;
  model.resetSession();
  receiver.reset();
  replay.end();
  if(incoming)xQueueReset(incoming);
  if(source==lilygo::Source::Demo)playback.start(model);
}

void reply(const char* text) {
  UsbLine line{};
  line.size=uint16_t(snprintf(line.text,sizeof(line.text),"%s\n",text));
  queueLine(line);
}
void replayLine(const char* line,Time now) {
  const bool ok=replay.handle(line,now,[&] {
    selectSource(lilygo::Source::Usb,now);
    if(usb)xQueueReset(usb);
  },[&](const zd8::Packet& packet,Time rx) {
    if(receiver.accept(model,packet,rx)) {++packets; frames+=packet.count;}
  },reply);
  if(!ok)++usbErrors;
}
void readUsb() {
  uint8_t chunk[256];
  // Up to one sender window per iteration; handle radio, controls and drawing between windows.
  for(unsigned i=0;i<18;++i) {
    const int available=Serial.available();
    if(available<=0)break;
    const size_t n=Serial.read(chunk,std::min<size_t>(sizeof(chunk),size_t(available)));
    if(!n)break;
    for(size_t j=0;j<n;++j)lines.feed(chunk[j],[](const char* s){replayLine(s,clockMs());});
  }
}
void setBacklight(uint8_t level) {
  if(level==backlight)return;
  // AW9364 starts at step 16 after the reset low interval. Each pulse steps down once.
  if(!backlight) {
    pinMode(TFT_BL,OUTPUT);digitalWrite(TFT_BL,LOW);delay(3);
    digitalWrite(TFT_BL,HIGH);delayMicroseconds(30);backlight=16;
  }
  const unsigned pulses=(16+backlight-level)%16;
  portENTER_CRITICAL(&backlightLock);
  for(unsigned i=0;i<pulses;++i) {digitalWrite(TFT_BL,LOW);digitalWrite(TFT_BL,HIGH);}
  portEXIT_CRITICAL(&backlightLock);
  backlight=level;
}
void buttons(Time now){
  if(digitalRead(BUTTON_2)==LOW){
    if(heldSince<0)heldSince=now;
    if(!switched&&now-heldSince>=1000){
      switched=true;joinScreen=false;
      selectSource(state.source==lilygo::Source::Gateway?lilygo::Source::Demo:lilygo::Source::Gateway,now);
    }
  }else{heldSince=-1;switched=false;}
  if(digitalRead(BUTTON_1)==LOW){
    if(nextSince<0)nextSince=now;
    if(!advanced&&now-nextSince>=40){
      advanced=true;
      if(state.source==lilygo::Source::Demo)playback.start(model,playback.current()+1);
      else joinScreen=!joinScreen;
      nextFrame=now;
    }
  }else{nextSince=-1;advanced=false;}
}
void report(Time now){
  if(!Serial||now-lastReport<1000)return;lastReport=now;
  portENTER_CRITICAL(&rxLock);const uint32_t lost=drops,peer=wrongPeer,len=wrongLength;portEXIT_CRITICAL(&rxLock);
  UsbLine msg{};
  const int n=snprintf(msg.text,sizeof(msg.text),
    "R boot=%08lx%08lx ms=%lu state=%s board=LILYGO_REMOTE replay=1 v=0.5.1 source=%s page=%s brightness=%u remote=%u packets=%lu frames=%lu gaps=%lu duplicates=%lu rx_drops=%lu usb_drops=%lu malformed=%lu wrong_peer=%lu auth_failures=%lu late_draws=%lu usb_errors=%lu\n",
    (unsigned long)(boot>>32),(unsigned long)boot,(unsigned long)now,
    state.source==lilygo::Source::Demo?"DEMO":state.source==lilygo::Source::Usb?"USB_REPLAY":!ready?"RADIO_ERROR":"RADIO",
    lilygo::sourceName(state.source),lilygo::pageName(state.controls.page),unsigned(backlight),unsigned(remote_server::running),
    (unsigned long)packets,(unsigned long)frames,(unsigned long)receiver.sequence.gaps,(unsigned long)receiver.sequence.rejected,
    (unsigned long)lost,(unsigned long)usbDrops,(unsigned long)(malformed+len),(unsigned long)peer,(unsigned long)authFail,(unsigned long)lateDraws,
    (unsigned long)usbErrors);
  if(n>0&&n<int(sizeof(msg.text))){msg.size=uint16_t(n);queueLine(msg);}
}
}
void setup(){
  pinMode(LCD_POWER_ON,OUTPUT);digitalWrite(LCD_POWER_ON,HIGH);
  pinMode(BUTTON_1,INPUT_PULLUP);pinMode(BUTTON_2,INPUT_PULLUP);
  Serial.setRxBufferSize(8192);Serial.begin(115200);Serial.setTxTimeoutMs(0);
  display.init();display.setRotation(1);display.setSwapBytes(true);display.fillScreen(TFT_BLACK);
  setBacklight(state.controls.brightness);
  // Keep the radio's internal heap available. The board normally provides 8 MB of OPI PSRAM.
  framebuffer=static_cast<uint16_t*>(heap_caps_malloc(320*170*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(!framebuffer)framebuffer=static_cast<uint16_t*>(heap_caps_malloc(320*170*2,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
  if(!framebuffer){display.setCursor(0,15);display.print("ZD8 display: enable OPI PSRAM");return;}
  incoming=xQueueCreate(64,sizeof(Incoming));usb=xQueueCreate(32,sizeof(UsbLine));
  boot=(uint64_t(esp_random())<<32)|esp_random();
  if(incoming&&kPairConfigured)ready=begin_radio(false)&&cipher.begin(kBroadcastKey)&&esp_now_register_recv_cb(onReceive)==ESP_OK;
  // About 1 MB of PSRAM for the tach masks; on failure the Tach page says so and the other pages still work.
  if(tachPage.begin(tachAlloc,heap_caps_free))tachPage.welcome(clockMs());
  remote_server::begin(kRadioChannel);
  nextFrame=clockMs();
}
void loop(){
  if(!framebuffer){delay(20);return;}
  const Time pollAt=clockMs();buttons(pollAt);receive();readUsb();pumpUsb();
  const Time now=clockMs();
  uint32_t changeId;
  if(remote_server::pending(state.controls,changeId)) {
    setBacklight(state.controls.brightness);joinScreen=false;nextFrame=now;
  }
  if(now>=nextFrame){
    const unsigned due=unsigned((now-nextFrame)/50)+1;
    if(due>1)lateDraws+=due-1;
    if(state.source==lilygo::Source::Demo){for(unsigned i=0;i<std::min(8U,due);++i)playback.tick(model);}
    else {
      model.screen.frame+=due-1;
      if(state.source==lilygo::Source::Usb)model.tick(replay.modelTime(now),replay.viewTime(now));
      else model.tick(now);
    }
    nextFrame+=Time(due)*50;
    if(joinScreen && remote_server::running)lilygo_ui::drawJoin(framebuffer,remote_server::network,remote_server::passphrase);
    else if(state.controls.page==lilygo::Page::Raijin)raijin::render(framebuffer,model.screen);
    else if(state.controls.page==lilygo::Page::Tach){
      tachPage.draw(framebuffer,tachInput(model.screen.view),now);
      if(!tachPage.ready()){raijin::Canvas canvas(framebuffer);canvas.text("TACH: NOT ENOUGH MEMORY",160,90,12,raijin::red,raijin::Center);}
    }
    else lilygo_ui::drawPage(framebuffer,model.screen,state.controls.page==lilygo::Page::Gear,lilygo::sourceName(state.source));
    if((joinScreen && !remote_server::running) || (!joinScreen && state.source==lilygo::Source::Gateway && !ready)){
      raijin::Canvas canvas(framebuffer);
      canvas.rect(0,133,320,20,0x2a0710);
      canvas.text(joinScreen?"WIFI INIT FAILED":kPairConfigured?"RADIO INIT FAILED":"PAIRING REQUIRED",160,147,12,raijin::red,raijin::Center);
    }
    display.pushImage(0,0,320,170,framebuffer);
    state.view=model.screen.view;
    const Time viewAt=state.source==lilygo::Source::Usb?replay.viewTime(now):now;
    state.fuelPercent=receiver.fuelPercent(viewAt);
    remote_server::publish(state,changeId,receiver.readings,model.screen,viewAt,now);
  }
  report(now);pumpUsb();delay(1);
}
