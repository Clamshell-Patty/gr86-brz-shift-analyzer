// Generated sketch copy of the LAB ONLY radio simulator application.
#include "build_requirements.h"
// LAB ONLY -- LILYGO wireless gateway simulator v0.3.2, 2026-11-15.
// USB controls synthetic bytes; no CAN peripheral, bus wiring or listener checks.
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <esp_idf_version.h>
#include <esp_timer.h>
#include <freertos/semphr.h>
#include "radio_link.h"
#include "broadcast_crypto.h"
#include "gateway_simulator.h"
#include "radio_timing.h"
using namespace zd8;
static TFT_eSPI screen;
static lab::Controls values;
static lab::Mode mode = lab::Manual;
static timing::Input commands;
static bool trace=false;
static uint64_t generated_us=0, encrypted_us=0, queued_us=0, returned_us=0, completed_us=0;
static bool completed_ok=false;
static uint32_t traced_sequence=0;
static broadcast::Cipher cipher;
static SemaphoreHandle_t done;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static uint32_t callback_errors=0, enqueue_errors=0, usb_drops=0, sent=0, generated=0;
static uint32_t sequence=0, last_send=0, last_status=0, last_auto=0, random_seed=1, sent_at=0;
static uint8_t boot_nonce[12];
static bool ready=false, busy=false, stalled=false;
static uint64_t session;
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
static void on_sent(const esp_now_send_info_t *, esp_now_send_status_t result) {
#else
static void on_sent(const uint8_t *, esp_now_send_status_t result) {
#endif
  const uint64_t stamp=uint64_t(esp_timer_get_time());
  portENTER_CRITICAL(&lock);
  completed_us=stamp; completed_ok=result==ESP_NOW_SEND_SUCCESS;
  if(!completed_ok) ++callback_errors;
  portEXIT_CRITICAL(&lock);
  xSemaphoreGive(done);
}
static void usb(const char *s) {
  if (!Serial) return;
  const size_t n=strlen(s);
  if (Serial.availableForWrite() >= int(n)) Serial.write(reinterpret_cast<const uint8_t *>(s), n);
  else ++usb_drops;
}
void setup() {
  pinMode(15,OUTPUT); digitalWrite(15,HIGH);
  Serial.setTxBufferSize(1024); Serial.begin(115200); Serial.setTxTimeoutMs(0);
  screen.init(); screen.setRotation(1); screen.fillScreen(TFT_BLACK);
  screen.setTextColor(TFT_YELLOW,TFT_BLACK); screen.setTextFont(2);
  screen.drawString("LAB ONLY - RADIO SIM v0.3.2",4,4);
  screen.drawString("USB control panel / no physical CAN",4,28);
  done=xSemaphoreCreateBinary();
  ready=done && kPairConfigured && begin_radio(true) && cipher.begin(kBroadcastKey) && esp_now_register_send_cb(on_sent)==ESP_OK;
  if (ready) {
    esp_fill_random(boot_nonce,sizeof(boot_nonce));
    session=uint64_t(get32(boot_nonce)) | (uint64_t(get32(boot_nonce+4))<<32);
    random_seed=esp_random();
  }
}
void loop() {
  const uint32_t now=millis();
  for (unsigned i=0;i<128 && Serial.available();++i) {
    const int result=commands.feed(char(Serial.read()));
    if(!result) continue;
    if(result<0) { usb("ERR command\n"); continue; }
    uint32_t id=0; const int diagnostic=timing::command(commands.line,trace,id);
    if(diagnostic==2) {
      const uint64_t stamp=uint64_t(esp_timer_get_time()); char reply[96];
      snprintf(reply,sizeof(reply),"TIME id=%lu us=%llu\n",(unsigned long)id,(unsigned long long)stamp); usb(reply);
    } else if(diagnostic==1 || lab::command(commands.line,values,mode)) usb("OK\n");
    else usb("ERR command\n");
  }
  if (mode==lab::Auto && elapsed(now,last_auto)>=500) { last_auto=now; values=lab::random_controls(random_seed); }
  if(busy) {
    if(xSemaphoreTake(done,0)==pdTRUE) {
      busy=false;
      if(trace) {
        uint64_t end; bool ok;
        portENTER_CRITICAL(&lock); end=completed_us; ok=completed_ok; portEXIT_CRITICAL(&lock);
        char line[240];
        snprintf(line,sizeof(line),"TX boot=%016llx seq=%lu gen=%llu enc=%llu queue=%llu returned=%llu done=%llu ok=%u\n",
          (unsigned long long)session,(unsigned long)traced_sequence,
          (unsigned long long)generated_us,(unsigned long long)encrypted_us,(unsigned long long)queued_us,
          (unsigned long long)returned_us,(unsigned long long)end,unsigned(ok));
        usb(line);
      }
    }
    else if(elapsed(now,sent_at)>1000) stalled=true;
  }
  if (ready && !busy && !stalled && mode!=lab::Off && elapsed(now,last_send)>=(mode==lab::Heartbeat ? 1000u : 50u)) {
    last_send=now;
    if(sequence==UINT32_MAX) stalled=true;
    else {
      Packet p{}; p.session=session; p.sequence=sequence++;
      lab::fill(p,values,now,mode==lab::Heartbeat);
      generated_us=uint64_t(esp_timer_get_time()); traced_sequence=p.sequence;
      generated+=p.count; p.health[Received]=generated; p.health[SendEnqueueFailures]=enqueue_errors;
      portENTER_CRITICAL(&lock); p.health[SendCallbackFailures]=callback_errors; portEXIT_CRITICAL(&lock);
      uint8_t plain[broadcast::kPlainMax], wire[broadcast::kMax];
      const size_t n=encode(p,plain,sizeof(plain));
      const size_t size=n ? cipher.seal(plain,n,boot_nonce,p.sequence,wire,sizeof(wire)) : 0;
      encrypted_us=uint64_t(esp_timer_get_time());
      busy=true; sent_at=now;
      queued_us=uint64_t(esp_timer_get_time());
      const esp_err_t result=size ? esp_now_send(kBroadcastMac,wire,size) : ESP_FAIL;
      returned_us=uint64_t(esp_timer_get_time());
      if(result!=ESP_OK) { ++enqueue_errors; busy=false; }
      else ++sent;
    }
  }
  if(elapsed(now,last_status)>=500) {
    last_status=now; uint32_t failures;
    portENTER_CRITICAL(&lock); failures=callback_errors; portEXIT_CRITICAL(&lock);
    char line[320];
    snprintf(line,sizeof(line),"SIM v=0.3.2 ready=%u stalled=%u mode=%u rpm=%d speed=%d gear=%d throttle=%d brake=%d clutch=%d oil=%d coolant=%d sent=%lu enqueue_errors=%lu callback_errors=%lu usb_drops=%lu\n",
      unsigned(ready),unsigned(stalled),unsigned(mode),values.rpm,values.speed,values.gear,values.throttle,values.brake,values.clutch,values.oil,values.coolant,
      (unsigned long)sent,(unsigned long)enqueue_errors,(unsigned long)failures,(unsigned long)usb_drops);
    usb(line);
    screen.fillRect(0,60,320,110,TFT_BLACK); screen.setCursor(4,62);
    screen.setTextColor(ready && !stalled ? TFT_GREEN : TFT_RED,TFT_BLACK);
    screen.printf("Radio %s   mode %u\nRPM %d   km/h %d   gear %d\nSent %lu   local errors %lu\nNo listener checks",
      !ready ? "ERROR" : stalled ? "STALLED" : mode==lab::Off ? "OFF" : "READY",unsigned(mode),values.rpm,values.speed,values.gear,(unsigned long)sent,(unsigned long)(enqueue_errors+failures));
  }
  delay(1);
}
