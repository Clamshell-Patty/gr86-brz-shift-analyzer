// Waveshare AMOLED V2 receiver v0.3.7, 2026-11-21.
// Same display application for the configured telemetry source; no CAN driver.
#include "build_requirements.h"
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include "Adafruit_XCA9554.h"
#include "waveshare_pages.h"
#include "instruments.h"
#include "preview_swipe.h"
#include "screen_canvas.h"
#include <Preferences.h>
#include <TouchDrv.hpp>
#include <ImuDrv.hpp>
#include <esp_timer.h>
#include "radio_link.h"
#include "broadcast_crypto.h"
#include "display_dashboard.h"
#include "radio_timing.h"
#include "voice_player.h"
#if __has_include("vehicle_source_local.h")
#include "vehicle_source_local.h"
#else
// Not provisioned: no vehicle gateway is accepted until tools/make_broadcast_key.py writes this file.
constexpr uint8_t kVehicleSourceMac[6]{};
#endif
using namespace zd8;
struct Incoming { uint64_t at_us; uint32_t at; uint16_t size; uint8_t data[broadcast::kMax]; };
static QueueHandle_t incoming;
static broadcast::Cipher cipher;
static dashboard::Telemetry telemetry;
static portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
static uint32_t drops=0, lengths=0, peers=0, auth=0, malformed=0, usb_drops=0, last_status=0;
static Arduino_ESP32QSPI bus(12,11,4,5,6,7);
static Arduino_CO5300 panel(&bus,GFX_NOT_DEFINED,0,368,448,16,0,0,0);
static ScreenCanvas tile, next_tile;
static touchui::SwipeMotion motion;
static bool booting=true;
static uint32_t boot_done=0;
static uint16_t transfer[368*16];
static Adafruit_XCA9554 expander;
static pages::View drawn;
static touchui::State ui;
static touchui::Gesture gesture;
static touchui::RecentLoss recent_loss;
static touchui::Peaks peaks;
static touchui::Calibration calibration;
static pages::Hardware hardware;
static Preferences preferences;
static touchui::Settings saved_settings;
static TouchDrvCST816 touch;
static SensorQMI8658 imu;
static uint32_t last_touch=0,last_imu=0;
static uint8_t applied_brightness=0,drawn_brightness=0;
static touchui::Screen drawn_screen=touchui::Screen::Info;
static uint8_t drawn_page=255;
static bool panel_ready=false, first_draw=true;
static uint32_t last_draw=0, draw_us=0, draw_max_us=0, paints=0;
static bool ready=false, sd_pins_ready=false;
static uint64_t touch_down_us;
static recorder::Health record_health{};
// Set before registering the Wi-Fi callback. Switching sources restarts the receiver.
static const uint8_t *selected_sender=kVehicleSourceMac;
static voice::Policy voice_policy;
static bool begin_panel() {
  // Waveshare V2 Drawing_board setup.
  if(!Wire.begin(15,14)) return false;
  Wire.setTimeOut(20);
  if(!expander.begin(0x20)) return false;
  sd_pins_ready=expander.pinMode(7,OUTPUT) && expander.digitalWrite(7,HIGH);
  for(uint8_t i=0;i<3;++i) if(!expander.pinMode(i,OUTPUT) || !expander.digitalWrite(i,LOW)) return false;
  delay(20);
  for(uint8_t i=0;i<3;++i) if(!expander.digitalWrite(i,HIGH)) return false;
  delay(20);
  if(!panel.begin() || !tile.begin() || !next_tile.begin()) return false;
  panel.setBrightness(ui.settings.brightness); applied_brightness=ui.settings.brightness;
  panel.fillScreen(0); tile.fillScreen(0); next_tile.fillScreen(0); tile.setTextWrap(false);
  return true;
}
static bool probe(uint8_t address) {
  Wire.beginTransmission(address); return Wire.endTransmission()==0;
}
static void load_preferences() {
  hardware.storage=preferences.begin("zd8-screen",false);
  if(hardware.storage) {
    ui.simulator_source=preferences.getBool("simSource",false);
    uint8_t bytes[4]{};
    if(preferences.getBytesLength("pages")==sizeof(bytes) && preferences.getBytes("pages",bytes,sizeof(bytes))==sizeof(bytes) && (bytes[0]==2 || bytes[0]==3))
      ui.settings={bytes[1],uint8_t(bytes[2] | (bytes[0]==2 ? 0x80 : 0)),bytes[3]};
    uint8_t audio[9]{};
    if(preferences.getBytesLength("audio")==sizeof(audio)&&preferences.getBytes("audio",audio,sizeof(audio))==sizeof(audio)&&audio[0]==1){
      ui.settings.volume=audio[1];ui.settings.g_voice=audio[2];
      ui.settings.down_rpm=uint16_t(audio[3])|(uint16_t(audio[4])<<8);
      ui.settings.up_rpm=uint16_t(audio[5])|(uint16_t(audio[6])<<8);
      ui.settings.warn_rpm=uint16_t(audio[7])|(uint16_t(audio[8])<<8);
    }
    touchui::VerticalMap map;
    if(preferences.getBytesLength("touchY")==sizeof(map) && preferences.getBytes("touchY",&map,sizeof(map))==sizeof(map) && map.valid()) ui.touch_map=map;
    float bias[3]{};
    if(preferences.getBytesLength("gyro")==sizeof(bias) && preferences.getBytes("gyro",bias,sizeof(bias))==sizeof(bias)) {
      bool valid=true;for(float value:bias) if(!isfinite(value) || fabs(value)>10) valid=false;
      if(valid) { memcpy(hardware.bias,bias,sizeof(bias));hardware.calibrated=true; }
    }
  }
  float mount[6]{};
  if(hardware.storage && preferences.getBytesLength("mountV1")==sizeof(mount) && preferences.getBytes("mountV1",mount,sizeof(mount))==sizeof(mount)){
    float p,r; pages::level_angles(mount+3,mount+3,p,r);
    bool valid=isfinite(p) && isfinite(r);
    for(int i=0;i<3;++i) valid=valid && isfinite(mount[i]) && fabs(mount[i])<=3;
    if(valid){
      memcpy(hardware.bias,mount,3*sizeof(float));memcpy(hardware.gravity,mount+3,3*sizeof(float));
      hardware.level_valid=hardware.calibrated=true;
    }
  }
  selected_sender=ui.simulator_source?kGatewayMac:kVehicleSourceMac;
  ui.boot();saved_settings=ui.settings;hardware.saved=hardware.storage;
}
static void save_preferences() {
  if(ui.settings==saved_settings) return;
  const uint8_t bytes[]={3,ui.settings.brightness,ui.settings.enabled,ui.settings.home};
  const auto &a=ui.settings;
  const uint8_t audio[]={1,a.volume,a.g_voice,uint8_t(a.down_rpm),uint8_t(a.down_rpm>>8),uint8_t(a.up_rpm),uint8_t(a.up_rpm>>8),uint8_t(a.warn_rpm),uint8_t(a.warn_rpm>>8)};
  hardware.saved=hardware.storage && preferences.putBytes("pages",bytes,sizeof(bytes))==sizeof(bytes) && preferences.putBytes("audio",audio,sizeof(audio))==sizeof(audio);
  if(hardware.saved) saved_settings=ui.settings;
}
static void begin_sensors() {
  touch.setPins(-1,21);
  hardware.touch=touch.begin(Wire,CST816_SLAVE_ADDRESS,15,14);
  if(hardware.touch) touch.disableAutoSleep();
  hardware.imu=imu.begin(Wire,0x6B,15,14);
  if(hardware.imu) hardware.imu=imu.configAccel(AccelFullScaleRange::FS_4G,125.0f,SensorQMI8658::LpfMode::MODE_0) &&
    imu.configGyro(GyroFullScaleRange::FS_500_DPS,112.0f,SensorQMI8658::LpfMode::MODE_0) && imu.enableAccel() && imu.enableGyro();
  Wire.setTimeOut(20);
  snprintf(hardware.sender,sizeof(hardware.sender),"%02X:%02X:%02X:%02X:%02X:%02X",selected_sender[0],selected_sender[1],selected_sender[2],selected_sender[3],selected_sender[4],selected_sender[5]);
  hardware.channel=kRadioChannel;
}
static void poll_touch(uint32_t now) {
  if(!hardware.touch || elapsed(now,last_touch)<10) return;
  last_touch=now;const auto &points=touch.getTouchPoints();const bool down=points.getPointCount()>0;
  int x=0,y=0;if(down) { x=points[0].x;y=ui.align_step?points[0].y:ui.touch_map.apply(points[0].y);hardware.x=x;hardware.y=y; }
  if(booting){if(down&&now>1000)booting=false;return;}
  if(down && !gesture.active) touch_down_us=esp_timer_get_time();
  motion.feed(ui,gesture,down,x,y,now);
  if(!down&&!motion.visible())save_preferences();
  if(panel_ready && applied_brightness!=ui.settings.brightness) { panel.setBrightness(ui.settings.brightness);applied_brightness=ui.settings.brightness; }
}
static void poll_imu(uint32_t now) {
  calibration.tick(now);
  if(!hardware.imu || elapsed(now,last_imu)<20) return;
  last_imu=now;
  if(!imu.isDataReady()) return;
  AccelerometerData a;GyroscopeData g;
  if(!imu.readAccel(a) || !imu.readGyro(g)) return;
  hardware.acc[0]=a.mps2.x/9.80665f;hardware.acc[1]=a.mps2.y/9.80665f;hardware.acc[2]=a.mps2.z/9.80665f;
  hardware.gyro[0]=g.dps.x;hardware.gyro[1]=g.dps.y;hardware.gyro[2]=g.dps.z;
  const float acceleration[]={a.mps2.x,a.mps2.y,a.mps2.z};
  recorder::motion(esp_timer_get_time(),acceleration,hardware.gyro);
  const uint32_t dt=elapsed(now,hardware.motion_at);
  const float weight=!hardware.motion_seen || dt>=250 ? 1.f : float(dt)/(180.f+dt);
  for(int i=0;i<3;++i) hardware.smooth_acc[i]+=weight*(hardware.acc[i]-hardware.smooth_acc[i]);
  hardware.motion_seen=true;hardware.motion_at=now;
  const auto before=calibration.status;calibration.sample(hardware.acc,hardware.gyro);
  if(before==touchui::Calibration::Sampling && calibration.status==touchui::Calibration::Done) {
    float mount[6];
    memcpy(mount,calibration.bias,3*sizeof(float));memcpy(mount+3,calibration.gravity,3*sizeof(float));
    hardware.saved=hardware.storage && preferences.putBytes("mountV1",mount,sizeof(mount))==sizeof(mount);
    if(hardware.saved){memcpy(hardware.gravity,calibration.gravity,sizeof(hardware.gravity));hardware.level_valid=true;}
    // Apply only a successfully persisted stationary bias; keep the old zero on failure.
    if(hardware.saved) { memcpy(hardware.bias,calibration.bias,sizeof(hardware.bias));hardware.calibrated=true; }
  }
}
static void device_actions(uint32_t now) {
  if(ui.save_map){
    ui.save_map=false;
    hardware.saved=hardware.storage && preferences.putBytes("touchY",&ui.pending_map,sizeof(ui.pending_map))==sizeof(ui.pending_map);
    if(hardware.saved) ui.touch_map=ui.pending_map;
  }
  using touchui::RecordAction;
  const auto action=ui.record_action;
  ui.record_action=RecordAction::None;
  if(action==RecordAction::Start && calibration.status!=touchui::Calibration::Sampling) recorder::start(esp_timer_get_time(),ui.simulator_source,hardware.imu,hardware.calibrated,hardware.bias,record_health,hardware.level_valid,hardware.gravity);
  if(action==RecordAction::Stop) recorder::stop(esp_timer_get_time(),record_health);
  if(action==RecordAction::Flag) recorder::flag(touch_down_us);
  if(ui.switch_source){
    ui.switch_source=false;
    if(recorder::busy(recorder::status().phase)) return;
    if(hardware.storage && preferences.putBool("simSource",!ui.simulator_source)==1) ESP.restart();
    hardware.saved=false;
  }
  if(ui.reset_peaks) { peaks=touchui::Peaks{};ui.reset_peaks=false; }
  if(ui.calibrate_requested) {
    ui.calibrate_requested=false;
    if(hardware.imu && !recorder::busy(recorder::status().phase) && calibration.status!=touchui::Calibration::Sampling) calibration.start(now);
  }
  if(ui.check_requested) {
    ui.check_requested=false;
    // A failed probe reports a failed check; never disable an initialized driver.
    hardware.bus_ok=probe(0x20) && probe(0x15) && probe(0x6B);
    hardware.heap=ESP.getFreeHeap();
  }
}
#include "screen_startup.h"
static void draw_dashboard(uint32_t now) {
  // The parked recorder cards need fewer repaints than an animated swipe.
  const bool recorder_page=!booting && !motion.visible() && ui.screen==touchui::Screen::Info && ui.page==7;
  if(!panel_ready || elapsed(now,last_draw)<(recorder_page?200u:33u)) return;
  last_draw=now;const uint64_t start=esp_timer_get_time();
  static bool cached=false;
  static touchui::State cached_origin,cached_destination;
  const bool moving=!booting&&motion.visible();
  // During motion the spare canvas is an image, not a copy of panel output.
  const bool force_full=cached&&!moving;
  if(moving){
    if(!cached || cached_origin.page!=motion.origin.page || cached_origin.screen!=motion.origin.screen ||
       cached_destination.page!=motion.destination.page || cached_destination.screen!=motion.destination.screen){
      auto a=pages::make(motion.origin,telemetry,hardware,peaks,calibration,now,kPairConfigured,ready,recent_loss.active(now));
      auto b=pages::make(motion.destination,telemetry,hardware,peaks,calibration,now,kPairConfigured,ready,recent_loss.active(now));
      instruments::paint(tile,a,motion.origin);instruments::paint(next_tile,b,motion.destination);
      cached_origin=motion.origin;cached_destination=motion.destination;cached=true;
    }
  }else{
    cached=false;
    auto view=pages::make(ui,telemetry,hardware,peaks,calibration,now,kPairConfigured,ready,recent_loss.active(now));
    instruments::paint(tile,view,ui);
    if(booting){
      const bool live=telemetry.link(now,kPairConfigured,ready)==dashboard::Link::Live;
      if((live&&now>=2250)||now>=8000){if(!boot_done)boot_done=now;}
      if(boot_done&&elapsed(now,boot_done)>=420)booting=false;
      else draw_startup(tile,now,live,boot_done);
    }
  }
  auto *a=tile.getFramebuffer();auto *b=next_tile.getFramebuffer();
  const int other=motion.offset-motion.direction*motion.extent();
  for(int y=0;y<448;y+=16){
    for(int row=0;row<16;++row)for(int x=0;x<368;++x){int sx=x,sy=y+row;uint16_t color;
      if(moving){sx-=motion.axis==1?motion.offset:0;sy-=motion.axis==2?motion.offset:0;
        if(sx>=0&&sx<368&&sy>=0&&sy<448)color=a[sy*368+sx];
        else{sx=x-(motion.axis==1?other:0);sy=y+row-(motion.axis==2?other:0);color=sx>=0&&sx<368&&sy>=0&&sy<448?b[sy*368+sx]:0;}
      }else color=a[sy*368+sx];transfer[row*368+x]=color;
    }
    // Outside a swipe, send only changed 16-row strips. Reuse the spare canvas as last output.
    if(moving || force_full || memcmp(b+y*368,transfer,sizeof(transfer))!=0)panel.draw16bitRGBBitmap(0,y,transfer,368,16);
    if(!moving)memcpy(b+y*368,transfer,sizeof(transfer));
  }
  draw_us=uint32_t(esp_timer_get_time()-start);if(draw_us>draw_max_us)draw_max_us=draw_us;++paints;
}
static bool trace=false;
static timing::Input commands;
static void usb(const char *line) {
  if(!Serial) return;
  const size_t size=strlen(line);
  if(Serial.availableForWrite()>=int(size)) Serial.write(reinterpret_cast<const uint8_t *>(line),size);
  else ++usb_drops;
}
static void on_received(const esp_now_recv_info_t *info,const uint8_t *data,int size) {
  const uint64_t stamp=uint64_t(esp_timer_get_time());
  portENTER_CRITICAL(&lock);
  if(!info || memcmp(info->src_addr,selected_sender,6)) { ++peers; portEXIT_CRITICAL(&lock); return; }
  if(!data || size<int(broadcast::kMin) || size>int(broadcast::kMax)) { ++lengths; portEXIT_CRITICAL(&lock); return; }
  portEXIT_CRITICAL(&lock);
  Incoming item{}; item.at_us=stamp; item.at=millis(); item.size=uint16_t(size); memcpy(item.data,data,size_t(size));
  if(xQueueSend(incoming,&item,0)!=pdTRUE) { portENTER_CRITICAL(&lock); ++drops; portEXIT_CRITICAL(&lock); }
}
void setup() {
  Serial.setTxBufferSize(1024); Serial.begin(115200); Serial.setTxTimeoutMs(0);
  load_preferences();
  panel_ready=begin_panel();hardware.panel=panel_ready;
  begin_sensors();
  voice::begin();
  incoming=xQueueCreate(64,sizeof(Incoming));
  ready=incoming && kPairConfigured && begin_radio(false) && cipher.begin(kBroadcastKey) && esp_now_register_recv_cb(on_received)==ESP_OK;
  recorder::begin(sd_pins_ready);
}
void loop() {
  for(unsigned i=0;i<128 && Serial.available();++i) {
    const int result=commands.feed(char(Serial.read()));
    if(!result) continue;
    if(result<0) { usb("ERR command\n"); continue; }
    uint32_t id=0; const int diagnostic=timing::command(commands.line,trace,id);
    if(diagnostic==2) {
      const uint64_t stamp=uint64_t(esp_timer_get_time()); char reply[96];
      snprintf(reply,sizeof(reply),"TIME id=%lu us=%llu\n",(unsigned long)id,(unsigned long long)stamp); usb(reply);
    } else usb(diagnostic==1 ? "OK\n" : "ERR command\n");
  }
  Incoming item;
  for(unsigned i=0;incoming && i<64 && xQueueReceive(incoming,&item,0)==pdTRUE;++i) {
    uint8_t plain[broadcast::kPlainMax];
    const size_t n=cipher.open(item.data,item.size,plain,sizeof(plain));
    if(!n) { ++auth; continue; }
    Packet p{};
    if(!decode(plain,n,p)) { ++malformed; continue; }
    if(!telemetry.accept(p,item.at)) continue;
    const uint64_t decoded_us=uint64_t(esp_timer_get_time());
    recorder::packet(item.at_us,plain,uint16_t(n));
    if(trace) {
      char line[160];
      snprintf(line,sizeof(line),"RX boot=%016llx seq=%lu receive=%llu decoded=%llu count=%u\n",
        (unsigned long long)p.session,(unsigned long)p.sequence,
        (unsigned long long)item.at_us,(unsigned long long)decoded_us,unsigned(p.count)); usb(line);
    }
  }
  const uint32_t now=millis();
  uint32_t dropped,bad_length;portENTER_CRITICAL(&lock);dropped=drops;bad_length=lengths;portEXIT_CRITICAL(&lock);
  hardware.rx_errors=dropped+bad_length+auth+malformed;
  hardware.wlan_connected=WiFi.status()==WL_CONNECTED;
  recent_loss.observe(telemetry,hardware.rx_errors,now);
  record_health={dropped,telemetry.tracking.gaps,bad_length+auth+malformed};
  static uint32_t last_health;
  if(elapsed(now,last_health)>=1000) { last_health=now; recorder::health(esp_timer_get_time(),record_health); }
  poll_touch(now);device_actions(now);poll_imu(now);peaks.update(telemetry,now);
  hardware.record=recorder::status();
  draw_dashboard(millis());
  auto audio_view=pages::make(ui,telemetry,hardware,peaks,calibration,now,kPairConfigured,ready,recent_loss.active(now));
  voice::Sample sound;
  sound.live=telemetry.link(now,kPairConfigured,ready)==dashboard::Link::Live;
  sound.coolant=audio_view.coolant;sound.oil=audio_view.oil;sound.rpm=audio_view.rpm;sound.speed=audio_view.speed;sound.gear=audio_view.gear;sound.clutch=audio_view.clutch;
  sound.next=instruments::downshift(audio_view);sound.g=audio_view.motion?hypot(audio_view.forward,audio_view.right):NAN;
  voice::controls(ui.settings.volume,sound.live,uint8_t((isfinite(sound.coolant)?1u<<voice::WaterTemperature:0)|(isfinite(sound.oil)?1u<<voice::Temperature:0)|(isfinite(sound.rpm)?1u<<voice::Shifting:0)|(isfinite(sound.g)&&ui.settings.g_voice?1u<<voice::Force:0)));
  voice::Config config;config.down=ui.settings.down_rpm;config.up=ui.settings.up_rpm;config.rpm=ui.settings.warn_rpm;config.g=ui.settings.g_voice;
  voice_policy.tick(now,!booting&&panel_ready,config,sound,[](voice::Message m){voice::submit(m);});
  if(ui.voice_test){ui.voice_test=false;voice::submit(voice::message(voice::Test,voice::Rpm,now,3,voice::Rpm,voice::Online,2));}

  if(Serial && elapsed(now,last_status)>=500) {
    last_status=now; uint32_t d,l,w;
    portENTER_CRITICAL(&lock); d=drops; l=lengths; w=peers; portEXIT_CRITICAL(&lock);
    auto view=dashboard::make_view(telemetry,now,kPairConfigured,ready,false);
    const auto shown=pages::telemetry_view(telemetry,now,kPairConfigured,ready,recent_loss.active(now));
    view.banner=shown.rows[0].a;
    char line[640];
    const int n=snprintf(line,sizeof(line),"LINK v=0.3.7 state=%s rpm=%s speed=%s gear=%s oil=%s coolant=%s throttle=%s packets=%lu gaps=%lu duplicates=%lu rx_drops=%lu malformed=%lu wrong_peer=%lu auth_failures=%lu usb_drops=%lu panel=%u draw_us=%lu draw_max_us=%lu paints=%lu heap=%lu touch=%u imu=%u page=%u screen=%u gestures=%lu saved=%u audio=%u audio_errors=%lu\n",
      view.banner,view.rpm,view.speed,view.gear,view.oil,view.coolant,view.pedal,
      (unsigned long)telemetry.packets,(unsigned long)telemetry.tracking.gaps,(unsigned long)telemetry.tracking.rejected,
      (unsigned long)d,(unsigned long)(l+malformed),(unsigned long)w,(unsigned long)auth,(unsigned long)usb_drops,unsigned(panel_ready),
      (unsigned long)draw_us,(unsigned long)draw_max_us,(unsigned long)paints,(unsigned long)ESP.getFreeHeap(),unsigned(hardware.touch),unsigned(hardware.imu),unsigned(ui.page),unsigned(ui.screen),(unsigned long)ui.gestures,unsigned(hardware.saved),unsigned(voice::available()),(unsigned long)voice::failures());
    if(n>0 && n<int(sizeof(line)) && Serial.availableForWrite()>=n) Serial.write(reinterpret_cast<const uint8_t *>(line),size_t(n));
    else ++usb_drops;
  }
  delay(1);
}
