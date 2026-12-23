// ZD8 LILYGO display v0.5.26, 2026-12-23, Alcy2 start page (random-angle boot splash, blinking, animations, heel-and-toe spin, 0.4 g G-meter, ABS/TC boxes), EyeSight BRAKE overlay, live APA102 shift lights (startup animation, Fill4k, Adaptive Downshift, ABS/TC), slosh-rejected fuel model, Overview layout, cruise stalk control, phone .ZD8 logger with event flags, two-core WebSocket cluster.
#include <Arduino.h>
#include <WiFi.h>
#include <esp_timer.h>
#include <esp_arduino_version.h>
#include <esp_heap_caps.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <atomic>
#include <freertos/semphr.h>
#include <esp_system.h>
#include <esp_attr.h>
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
#include "shift_light.h"
#include "led_settings.h"
#include "anime_page.h"
#include "anime_demo.h"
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
// the held BUTTON_2 demo is the anime gauge's demo drive (anime_demo.h), shown on Alcy2 (
// the Raijin page slot); the RAIJIN scenarios stay in the source for the host tests but no button starts them now.
anime::DemoDrive drive;
anime::Brain brain;
lilygo::Page pageBeforeDemo=lilygo::Page::Raijin;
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
// v0.5.11: the model, receiver, replay, playback and state are shared by the two cores. Every use holds
// dataLock, briefly: the drawing loop copies the screen under it and draws from the copy.
SemaphoreHandle_t dataLock=nullptr;
// cruise stalk: a pull held 2 s sets this word and restarts; it survives the software reset, so the
// next boot starts on Overview with shift light preset 1. A power-up starts on the saved board settings.
constexpr uint32_t kStalkResetMagic=0x5354524cU;   // "STRL"
RTC_NOINIT_ATTR uint32_t stalkReset;
bool applyPresetOne=false;
int stalkSlot=-1;            // preset slot the stalk last chose, -1 before the first press
Time toastUntil=0;char toast[40]{};
struct Hold{Hold(){xSemaphoreTake(dataLock,portMAX_DELAY);}~Hold(){xSemaphoreGive(dataLock);}};
std::atomic<bool> redraw{false};   // a new source: draw at once
uint32_t shownChange=0;            // the phone control change the loop has applied
constexpr Time kFramePushMs=250;   // v0.5.12: longest gap between pushes when no packet arrives
UsbLine writing{};size_t written=0;
// v0.5.4 shift light bench test: knob on GPIO1, APA102 strip on FSPI (GPIO11 data, GPIO12 clock).
SPIClass ledSpi(FSPI);
shiftlight::Knob knob;
Time knobAt=0,ledAt=0,demoAt=0;
lilygo::Leds ledMode=lilygo::Leds::Live;
// the saved settings drive Live; Show runs the function demo with the settings the phone tried.
ledcfg::Settings ledBoard=ledcfg::defaults(),ledShown=ledcfg::defaults();
uint32_t ledBoardSeen=0,ledTrySeen=0;
bool bootAnimActive=false;
Time bootAnimStart=0;
const ledcfg::Settings& ledActive(){return ledMode==lilygo::Leds::Show?ledShown:ledBoard;}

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
// Core 0: one radio packet. Decryption and decoding run outside the lock; the model update inside it.
bool take(const Incoming& item){
  uint8_t data[zd8::kMaxPacket];
  const size_t bytes=cipher.open(item.bytes,item.size,data,sizeof(data));
  if(!bytes){++authFail;return false;}
  zd8::Packet p{};if(!zd8::decode(data,bytes,p)){++malformed;return false;}
  portENTER_CRITICAL(&rxLock);const uint32_t lost=drops;portEXIT_CRITICAL(&rxLock);
  {
    Hold h;
    if(state.source!=lilygo::Source::Gateway||item.rx<modeAt)return false;
    if(!receiver.accept(model,p,item.rx,lost!=consumedDrops))return false;
    consumedDrops=lost;++packets;frames+=p.count;
  }
  remote_server::logPacket(uint32_t(item.rx),data,bytes);   // phone data logger (no-op without a phone)
  if(Serial){
    UsbLine l{};l.text[0]='P';l.text[1]=' ';constexpr char hex[]="0123456789abcdef";
    for(size_t i=0;i<bytes;++i){l.text[2+2*i]=hex[data[i]>>4];l.text[3+2*i]=hex[data[i]&15];}
    l.text[2+bytes*2]='\n';l.size=uint16_t(3+bytes*2);queueLine(l);
  }
  return true;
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

// Caller holds dataLock.
void selectSource(lilygo::Source source,Time now) {
  state.source=source;
  modeAt=now;redraw=true;
  model.resetSession();
  receiver.reset();
  replay.end();
  if(incoming)xQueueReset(incoming);
  brain.reset();
  if(source==lilygo::Source::Demo)drive.start(model);
}

void reply(const char* text) {
  UsbLine line{};
  line.size=uint16_t(snprintf(line.text,sizeof(line.text),"%s\n",text));
  queueLine(line);
}
// Core 0. Returns true when a recorded packet reached the model.
bool replayLine(const char* line,Time now) {
  Hold h;
  bool took=false;
  const bool ok=replay.handle(line,now,[&] {
    selectSource(lilygo::Source::Usb,now);
    if(usb)xQueueReset(usb);
  },[&](const zd8::Packet& packet,Time rx) {
    if(receiver.accept(model,packet,rx)) {++packets; frames+=packet.count; took=true;}
  },reply);
  if(!ok)++usbErrors;
  return took;
}
bool readUsb() {
  uint8_t chunk[256];
  bool took=false;
  // Up to one sender window per iteration; handle radio, controls and drawing between windows.
  for(unsigned i=0;i<18;++i) {
    const int available=Serial.available();
    if(available<=0)break;
    const size_t n=Serial.read(chunk,std::min<size_t>(sizeof(chunk),size_t(available)));
    if(!n)break;
    for(size_t j=0;j<n;++j)lines.feed(chunk[j],[&](const char* s){took|=replayLine(s,clockMs());});
  }
  return took;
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
shiftlight::LcdDrive screenDrive(){
  if(state.controls.knob&&std::isfinite(knob.x))return shiftlight::lcdKnobDrive(knob.x);
  return shiftlight::LcdDrive{state.controls.brightness,256};
}
// Always 20 LEDs: a shorter strip ignores the rest, and LEDs past a smaller count are cleared.
void sendLeds(const shiftlight::Rgb* px){
  uint8_t bytes[shiftlight::frameBytes(ledcfg::kMax)];
  const size_t n=shiftlight::frame(px,ledcfg::kMax,bytes,sizeof(bytes));
  if(!n)return;
  ledSpi.beginTransaction(SPISettings(shiftlight::kSpiHz,MSBFIRST,SPI_MODE0));
  ledSpi.writeBytes(bytes,n);
  ledSpi.endTransaction();
}
// Strip inputs from the display's view (caller holds dataLock).
ledcfg::Inputs ledInputsLocked(Time now){
  ledcfg::Inputs in;
  const auto& v=model.screen.view;
  if(v.link!=raijin::Link::Live&&v.link!=raijin::Link::Loss&&v.link!=raijin::Link::Stale)return in;
  in.rpm=std::isfinite(v.rpm)?float(v.rpm):NAN;
  in.oilC=std::isfinite(v.oil)?float(v.oil):NAN;
  const Time viewAt=state.source==lilygo::Source::Usb?replay.viewTime(now):now;
  const auto turns=receiver.turns(viewAt);
  in.turnL=turns.left;in.turnR=turns.right;
  in.turnLLamp=turns.leftLamp;in.turnRLamp=turns.rightLamp;
  in.turnLiveValid=(state.source!=lilygo::Source::Demo);
  if(state.source!=lilygo::Source::Demo){
    in.abs=receiver.absActive(viewAt);
    in.vsc=receiver.tcActive(viewAt);
    in.brake=receiver.eyesightBrake(viewAt);
    in.ldwL=receiver.ldwLeft(viewAt);
    in.ldwR=receiver.ldwRight(viewAt);
    in.rpmRate=receiver.rpmRate(viewAt);
    const auto b=receiver.bsm(viewAt);
    in.bsmLAdj=b.leftAdj;in.bsmLApp=b.leftApp;in.bsmRAdj=b.rightAdj;in.bsmRApp=b.rightApp;
    in.dist=receiver.eyesightDist(viewAt);
  }
  if(v.gear>='1'&&v.gear<='6'){
    in.gear=uint8_t(v.gear-'0');
    if(in.gear>=2&&std::isfinite(v.speed))in.downRpm=float(raijin::target(v.speed,int(in.gear)-1));
  }
  return in;
}
zd8::fuel::SavedState loadFuelNvs(){
  zd8::fuel::SavedState s{};
  Preferences prefs;
  if(prefs.begin("zd8-fuel",true)){
    if(prefs.getBytesLength("state")==sizeof(s))prefs.getBytes("state",&s,sizeof(s));
    prefs.end();
  }
  return s;
}
void saveFuelNvs(const zd8::fuel::SavedState& s){
  Preferences prefs;
  if(prefs.begin("zd8-fuel",false)){
    prefs.putBytes("state",&s,sizeof(s));
    prefs.end();
  }
}
// Knob sampled every 20 ms on loop(); LED rendering runs on a dedicated 50.0 Hz Core-1 task so
// LCD frame pushes (~40-60 ms) never cause 3/6 Hz BSM or 8 Hz shift flashes to alias.
void sampleKnob(Time now){
  if(now-knobAt>=Time(shiftlight::kSampleMs)){
    const float dt=knobAt?float(now-knobAt):float(shiftlight::kSampleMs);
    knobAt=now;
    knob.sample(float(analogReadMilliVolts(shiftlight::kKnobPin)),dt);
    {
      Hold h;
      auto& k=state.shift;
      k.mv=std::isfinite(knob.mv)?int32_t(std::lround(knob.mv)):-1;
      k.x=knob.x;
      k.lcd=std::isfinite(knob.x)?shiftlight::lcdKnobDrive(knob.x).hw:0;
      k.led=ledcfg::scale(ledActive(),state.controls.knob&&std::isfinite(knob.x)?knob.x:lilygo::sliderX(state.controls.brightness));
    }
    if(state.controls.knob)setBacklight(screenDrive().hw);
  }
}
void ledTask(void*){
  TickType_t wake=xTaskGetTickCount();
  for(;;){
    const Time now=clockMs();
    shiftlight::Rgb px[ledcfg::kMax]{};
    const char* step="off";
    float scale=0.f;
    lilygo::Leds mode;
    ledcfg::Settings cfgSnap;
    ledcfg::Inputs in;
    Time demoStart=0,bootStart=0;
    bool bootOn=false;
    {
      Hold h;
      mode=ledMode;
      scale=state.shift.led;
      demoStart=demoAt;
      if(mode==lilygo::Leds::Show)cfgSnap=ledShown;
      else cfgSnap=ledBoard;
      bootOn=bootAnimActive;
      bootStart=bootAnimStart;
      if(mode==lilygo::Leds::Live&&!bootOn)in=ledInputsLocked(now);
    }
    const uint32_t t=uint32_t(now-demoStart);
    if(mode==lilygo::Leds::Demo)step=shiftlight::demo(t,px,cfgSnap.count);
    else if(mode==lilygo::Leds::Show)step=ledcfg::show(cfgSnap,t,px);
    else if(mode==lilygo::Leds::Live){
      if(bootOn&&now>=bootStart&&ledcfg::renderBoot(uint32_t(now-bootStart),cfgSnap.count,px)){step="boot";}
      else{
        if(bootOn){Hold h;bootAnimActive=false;in=ledInputsLocked(now);}
        ledcfg::render(cfgSnap,in,uint32_t(now),px);step="live";
      }
    }
    {Hold h;state.shift.step=step;}
    for(auto& p:px)p=shiftlight::scaled(p,scale);
    sendLeds(px);
    vTaskDelayUntil(&wake,pdMS_TO_TICKS(shiftlight::kSampleMs));
  }
}
void buttons(Time now){
  if(digitalRead(BUTTON_2)==LOW){
    if(heldSince<0)heldSince=now;
    if(!switched&&now-heldSince>=1000){
      switched=true;joinScreen=false;
      lilygo::Page show;
      {
        Hold h;
        const bool toDemo=state.source==lilygo::Source::Gateway;
        // the demo drive opens on Alcy2 (the Raijin slot since ); leaving it returns to the page before.
        if(toDemo)pageBeforeDemo=state.controls.page;
        show=toDemo?lilygo::Page::Raijin:pageBeforeDemo;
        selectSource(toDemo?lilygo::Source::Demo:lilygo::Source::Gateway,now);
      }
      remote_server::requestPage(show);
    }
  }else{heldSince=-1;switched=false;}
  if(digitalRead(BUTTON_1)==LOW){
    if(nextSince<0)nextSince=now;
    if(!advanced&&now-nextSince>=40){
      advanced=true;
      Hold h;
      if(state.source==lilygo::Source::Demo){drive.start(model,drive.chapter()+1);brain.reset();}   // next chapter of the drive
      else joinScreen=!joinScreen;
      nextFrame=now;
    }
  }else{nextSince=-1;advanced=false;}
}
// cruise stalk
// Up cycles shift light presets (skipping empty), down cycles LCD pages, pull held 2 s restarts with preset 1. The side button is never used (it switches
// cruise on), and stalk_control.h counts presses only while the car says cruise main is off. Only live
// gateway data counts: presses in a USB replay or the demo are dropped. A preset chosen here is not saved.
void showToast(const char* text,Time now){std::snprintf(toast,sizeof(toast),"%s",text);toastUntil=now+1500;nextFrame=now;}
bool usePreset(unsigned slot,Time now){
  ledcfg::Settings s;
  if(!remote_server::ledPreset(slot,s))return false;
  ledBoard=s;
  if(ledMode!=lilygo::Leds::Show)ledShown=s;
  ledAt=0;stalkSlot=int(slot);
  char t[40];
  if(s.name[0])std::snprintf(t,sizeof(t),"LED P%u: %s",slot+1,s.name);
  else std::snprintf(t,sizeof(t),"LED PRESET %u",slot+1);
  showToast(t,now);
  return true;
}
// Next filled slot after the current one. Before the first press, "current" is the slot that matches the
// running settings, if any, so the first press always changes something.
void nextPreset(Time now){
  int from=stalkSlot;
  if(from<0){
    static char mine[ledcfg::kTextMax],slot[ledcfg::kTextMax];
    ledcfg::Settings s;
    if(ledcfg::encode(ledBoard,mine,sizeof(mine)))
      for(unsigned k=0;k<ledcfg::kSlots&&from<0;++k)
        if(remote_server::ledPreset(k,s)&&ledcfg::encode(s,slot,sizeof(slot))&&!std::strcmp(mine,slot))from=int(k);
  }
  for(unsigned i=1;i<=ledcfg::kSlots;++i)
    if(usePreset(unsigned(from+int(i)+int(ledcfg::kSlots))%ledcfg::kSlots,now))return;
  showToast("NO SHIFT LIGHT PRESETS",now);
}
void stalkControls(Time now){
  int pages=0,presets=0;bool restart=false;
  {
    Hold h;
    stalk::Press p;
    while(receiver.stalk.take(p)){
      if(state.source!=lilygo::Source::Gateway)continue;
      if(p==stalk::Press::Down)++pages;
      else if(p==stalk::Press::Up)++presets;
      else if(p==stalk::Press::PullHold)restart=true;
    }
  }
  if(restart){stalkReset=kStalkResetMagic;delay(20);esp_restart();}
  if(pages){
    lilygo::Controls requested;uint32_t id;
    remote_server::pending(requested,id);   // step from the newest requested page, including a phone change not yet drawn
    remote_server::requestPage(lilygo::stepPage(requested.page,pages));
  }
  for(int i=0;i<presets;++i)nextPreset(now);
}
void report(Time now){
  if(!Serial||now-lastReport<1000)return;lastReport=now;
  Hold h;
  portENTER_CRITICAL(&rxLock);const uint32_t lost=drops,peer=wrongPeer,len=wrongLength;portEXIT_CRITICAL(&rxLock);
  UsbLine msg{};
  const int n=snprintf(msg.text,sizeof(msg.text),
    "R boot=%08lx%08lx ms=%lu state=%s board=LILYGO_REMOTE replay=1 v=0.5.26 source=%s page=%s brightness=%u knob=%s knob_mv=%ld leds=%s remote=%u packets=%lu frames=%lu gaps=%lu duplicates=%lu rx_drops=%lu usb_drops=%lu malformed=%lu wrong_peer=%lu auth_failures=%lu late_draws=%lu usb_errors=%lu push=%d push_sent=%lu push_dropped=%lu stalk=%lu stalk_blocked=%lu log=%d log_msgs=%lu log_drops=%lu log_fails=%lu\n",
    (unsigned long)(boot>>32),(unsigned long)boot,(unsigned long)now,
    state.source==lilygo::Source::Demo?"DEMO":state.source==lilygo::Source::Usb?"USB_REPLAY":!ready?"RADIO_ERROR":"RADIO",
    lilygo::sourceName(state.source),lilygo::pageName(state.controls.page),unsigned(backlight),state.controls.knob?"on":"off",(long)state.shift.mv,
    lilygo::ledsName(ledMode),unsigned(remote_server::running),
    (unsigned long)packets,(unsigned long)frames,(unsigned long)receiver.sequence.gaps,(unsigned long)receiver.sequence.rejected,
    (unsigned long)lost,(unsigned long)usbDrops,(unsigned long)(malformed+len),(unsigned long)peer,(unsigned long)authFail,(unsigned long)lateDraws,
    (unsigned long)usbErrors,remote_server::pushCount.load(),(unsigned long)remote_server::pushSent,(unsigned long)remote_server::pushDropped,
    (unsigned long)receiver.stalk.presses,(unsigned long)receiver.stalk.blocked,
    remote_server::logFd.load()>=0?1:0,(unsigned long)remote_server::logMessages,(unsigned long)remote_server::logDrops(),(unsigned long)remote_server::logSendFails);
  if(n>0&&n<int(sizeof(msg.text))){msg.size=uint16_t(n);queueLine(msg);}
}
// Core 0: show the newest reading and push it to the phone now, not at the next LCD frame.
void publishNow(){
  Hold h;
  const Time now=clockMs();
  const bool usbSource=state.source==lilygo::Source::Usb;
  const Time viewAt=usbSource?replay.viewTime(now):now;
  model.refresh(usbSource?replay.modelTime(now):now,viewAt);
  state.view=model.screen.view;
  state.fuelPercent=receiver.fuelPercent(viewAt);
  state.fuel=receiver.fuelView();
  remote_server::publish(state,shownChange,receiver.readings,model.screen,viewAt,now);
}
// v0.5.11 core 0 task, beside the radio: it wakes the moment a gateway packet is queued, puts it in the
// model and pushes the reading to the phone. It also owns USB (replay input and every line out), so a
// frame being drawn on core 1 never holds up a packet, a reply or a report.
void dataTask(void*){
  for(;;){
    Incoming item{};
    bool took=false;
    if(xQueueReceive(incoming,&item,pdMS_TO_TICKS(2))==pdTRUE){
      took|=take(item);
      for(int n=0;n<31&&xQueueReceive(incoming,&item,0)==pdTRUE;++n)took|=take(item);
    }
    took|=readUsb();
    if(took)publishNow();
    {
      zd8log::Counters c;
      portENTER_CRITICAL(&rxLock);c.radioQueueDrops=drops;c.badPackets=malformed+authFail+wrongLength;portEXIT_CRITICAL(&rxLock);
      c.sequenceGaps=receiver.sequence.gaps;c.boot=uint32_t(boot);
      remote_server::logPump(clockMs(),c);
    }
    for(int n=0;n<8&&usb&&(writing.size||uxQueueMessagesWaiting(usb));++n){
      const size_t before=written;const uint16_t size=writing.size;
      pumpUsb();
      if(writing.size==size&&written==before&&size)break;   // USB full; try again next round
    }
  }
}
}
void setup(){
  applyPresetOne=esp_reset_reason()==ESP_RST_SW&&stalkReset==kStalkResetMagic;   // 
  stalkReset=0;
  pinMode(LCD_POWER_ON,OUTPUT);digitalWrite(LCD_POWER_ON,HIGH);
  pinMode(BUTTON_1,INPUT_PULLUP);pinMode(BUTTON_2,INPUT_PULLUP);
  Serial.setRxBufferSize(8192);Serial.begin(115200);Serial.setTxTimeoutMs(0);
  display.init();display.setRotation(1);display.setSwapBytes(true);display.fillScreen(TFT_BLACK);
  setBacklight(screenDrive().hw);
  analogSetPinAttenuation(shiftlight::kKnobPin,ADC_11db);
  ledSpi.begin(shiftlight::kClockPin,-1,shiftlight::kDataPin,-1);
  // Keep the radio's internal heap available. The board normally provides 8 MB of OPI PSRAM.
  framebuffer=static_cast<uint16_t*>(heap_caps_malloc(320*170*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(!framebuffer)framebuffer=static_cast<uint16_t*>(heap_caps_malloc(320*170*2,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
  if(!framebuffer){display.setCursor(0,15);display.print("ZD8 display: enable OPI PSRAM");return;}
  incoming=xQueueCreate(64,sizeof(Incoming));usb=xQueueCreate(32,sizeof(UsbLine));dataLock=xSemaphoreCreateMutex();
  if(!incoming||!usb||!dataLock){display.setCursor(0,15);display.print("ZD8 display: out of memory");framebuffer=nullptr;return;}
  boot=(uint64_t(esp_random())<<32)|esp_random();
  if(incoming&&kPairConfigured)ready=begin_radio(false)&&cipher.begin(kBroadcastKey)&&esp_now_register_recv_cb(onReceive)==ESP_OK;
  // About 1 MB of PSRAM for the tach masks; on failure the Tach page says so and the other pages still work.
  if(tachPage.begin(tachAlloc,heap_caps_free))tachPage.welcome(clockMs());
  receiver.beginFuel(loadFuelNvs(),true);
  remote_server::begin(kRadioChannel);
  {
    ledcfg::Settings board,trial;
    uint32_t boardId=0,tryId=0;
    remote_server::ledSettings(board,boardId,trial,tryId);
    if(boardId){ledBoard=board;ledShown=board;ledBoardSeen=boardId;}
    if(ledBoard.bootAnim){
      bootAnimStart=clockMs();
      bootAnimActive=true;
      brain.startBoot(bootAnimStart,uint32_t(boot));
    }
  }
  nextFrame=clockMs();
  xTaskCreatePinnedToCore(dataTask,"zd8-data",8192,nullptr,5,nullptr,0);
  xTaskCreatePinnedToCore(ledTask,"zd8-leds",4096,nullptr,3,nullptr,1);
}
// Core 1: buttons, phone settings, knob and LCD frames. LEDs run on ledTask (50 Hz); radio/USB on core 0.
void loop(){
  if(!framebuffer){delay(20);return;}
  buttons(clockMs());
  stalkControls(clockMs());
  Time now=clockMs();
  uint32_t changeId;
  lilygo::Controls controls;
  if(remote_server::pending(controls,changeId)) {
    Hold h;
    state.controls=controls;shownChange=changeId;
    setBacklight(screenDrive().hw);joinScreen=false;nextFrame=now;
    if(state.controls.leds!=ledMode){
      ledMode=state.controls.leds;demoAt=now;
      if(ledMode!=lilygo::Leds::Show)ledShown=ledBoard;
    }
  }
  {
    // settings saved or tried on the phone page.
    static ledcfg::Settings board,trial;
    uint32_t boardId,tryId;
    remote_server::ledSettings(board,boardId,trial,tryId);
    if(boardId!=ledBoardSeen||tryId!=ledTrySeen){
      Hold h;
      if(boardId!=ledBoardSeen){ledBoardSeen=boardId;ledBoard=board;if(ledMode!=lilygo::Leds::Show)ledShown=board;}
      if(tryId!=ledTrySeen){ledTrySeen=tryId;ledShown=trial;demoAt=now;}
    }
    if(applyPresetOne&&ledBoardSeen){applyPresetOne=false;usePreset(0,now);}   // after a stalk restart
  }
  if(redraw.exchange(false))nextFrame=now;
  sampleKnob(now);
  if(now>=nextFrame){
    const unsigned due=unsigned((now-nextFrame)/50)+1;
    if(due>1)lateDraws+=due-1;
    // Tick the model and copy the screen under the lock; draw from the copy, so core 0 never waits for a draw.
    static raijin::Screen screen;
    static lilygo_ui::DashExtras dash;        // Overview: fuel, air, phone, shift assistant
    static lilygo_ui::ShiftAssist assist;
    static Time phoneAt=-1000; static bool phone=false;
    lilygo::Source source;
    lilygo::Page page;
    double latG=NAN,longG=NAN;
    bool absOn=false,tcOn=false,brakeAlert=false,fuelSlosh=false,doFuelSave=false;
    zd8::fuel::SavedState fuelToSave{};
    {
      Hold h;
      now=clockMs();
      source=state.source;page=state.controls.page;
      if(source==lilygo::Source::Demo){for(unsigned i=0;i<std::min(8U,due);++i)drive.tick(model);}
      else {
        model.screen.frame+=due-1;
        if(source==lilygo::Source::Usb)model.tick(replay.modelTime(now),replay.viewTime(now));
        else model.tick(now);
      }
      screen=model.screen;
      state.view=model.screen.view;
      const Time viewAt=source==lilygo::Source::Usb?replay.viewTime(now):now;
      state.fuelPercent=receiver.fuelPercent(viewAt);
      state.fuel=receiver.fuelView();
      if(source!=lilygo::Source::Demo)doFuelSave=receiver.consumeFuelSave(fuelToSave);
      dash.fuelL=state.fuel.remainingValid?double(state.fuel.remainingL)
                :(std::isfinite(state.fuelPercent.value)?state.fuelPercent.value*0.5:NAN);   // v0.5.25 slosh-rejected fuel model
      dash.airC=receiver.airC(viewAt).value;
      if(source==lilygo::Source::Demo){dash.fuelL=drive.fuelL();dash.airC=drive.airC();latG=drive.latG();longG=drive.longG();}   // 
      else{
        latG=receiver.latG(viewAt);longG=receiver.longG(viewAt);
        absOn=receiver.absActive(viewAt);tcOn=receiver.tcActive(viewAt);brakeAlert=receiver.eyesightBrake(viewAt);
        fuelSlosh=state.fuel.sloshAlert;
      }
    }
    if(doFuelSave)saveFuelNvs(fuelToSave);
    if(now-phoneAt>=1000){phoneAt=now;phone=remote_server::running&&WiFi.softAPgetStationNum()>0;}
    dash.phone=phone;
    assist.update(screen,dash);
    nextFrame+=Time(due)*50;
    if(joinScreen && remote_server::running)lilygo_ui::drawJoin(framebuffer,remote_server::network,remote_server::passphrase);
    else if(page==lilygo::Page::Raijin)anime::draw(framebuffer,brain.update(screen,dash.fuelL,dash.airC,latG,longG,absOn,tcOn,fuelSlosh));   // Alcy2 + ABS/TC boxes + slosh flash
    else if(page==lilygo::Page::Tach){
      tachPage.draw(framebuffer,tachInput(screen.view),now);
      if(!tachPage.ready()){raijin::Canvas canvas(framebuffer);canvas.text("TACH: NOT ENOUGH MEMORY",160,90,12,raijin::red,raijin::Center);}
    }
    else lilygo_ui::drawPage(framebuffer,screen,page==lilygo::Page::Gear,lilygo::sourceName(source),dash);
    if((joinScreen && !remote_server::running) || (!joinScreen && source==lilygo::Source::Gateway && !ready)){
      raijin::Canvas canvas(framebuffer);
      canvas.rect(0,133,320,20,0x2a0710);
      canvas.text(joinScreen?"WIFI INIT FAILED":kPairConfigured?"RADIO INIT FAILED":"PAIRING REQUIRED",160,147,12,raijin::red,raijin::Center);
    }
    if(now<toastUntil)anime::drawToast(framebuffer,toast);
    if(brakeAlert)anime::drawBrakeAlert(framebuffer);
    shiftlight::dimFramebuffer(framebuffer,320*170,screenDrive().pxGain);
    display.pushImage(0,0,320,170,framebuffer);
    // v0.5.12: core 0 already pushed every packet, so a frame pushes only what changed without one: the
    // demo drive, a phone setting, a link state change (Stale, Lost), and at least every 250 ms for the
    // knob and as the phone's keep-alive. Otherwise the frame only stores the state for polling.
    {
      Hold h;
      static uint32_t pushedChange=0;
      static raijin::Link pushedLink=raijin::Link::Wait;
      const Time viewAt=state.source==lilygo::Source::Usb?replay.viewTime(now):now;
      const bool push=state.source==lilygo::Source::Demo||shownChange!=pushedChange||state.view.link!=pushedLink||
                      now-remote_server::pushedAt.load()>=kFramePushMs;
      if(push){pushedChange=shownChange;pushedLink=state.view.link;}
      remote_server::publish(state,shownChange,receiver.readings,model.screen,viewAt,now,push);
    }
  }
  report(now);delay(1);
}
