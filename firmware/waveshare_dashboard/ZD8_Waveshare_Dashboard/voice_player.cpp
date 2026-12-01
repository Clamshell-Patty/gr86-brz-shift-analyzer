#include <Arduino.h>
#include <ESP_I2S.h>
#include <atomic>
#include "es8311.h"
#include "voice_player.h"
#include "voice_assets.h"
namespace zd8 { namespace voice {
static I2SClass output;
static Pending pending;
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static std::atomic<uint8_t> volume{55};
static std::atomic<bool> live{false};
static std::atomic<uint8_t> validity{0};
static std::atomic<uint32_t> errors{0};
static bool initialized=false;
static bool telemetryMessage(Category c){return c==Temperature||c==WaterTemperature||c==Shifting||c==Force;}
static bool playable(const Message &m){return volume.load()>0&&(!telemetryMessage(m.category)||(live.load()&&(validity.load()&(1u<<m.category))));}
static bool write(const uint8_t *p,size_t n){
 size_t offset=0;
 while(offset<n){size_t wrote=output.write(p+offset,n-offset);if(!wrote){++errors;return false;}offset+=wrote;}
 return true;
}
static void worker(void*){
 int16_t stereo[512];
 for(;;){
  Message m;portENTER_CRITICAL(&mux);bool found=pending.take(millis(),m);portEXIT_CRITICAL(&mux);
  if(!found){vTaskDelay(pdMS_TO_TICKS(10));continue;}
  if(!playable(m))continue;
  digitalWrite(46,HIGH);
  bool ok=true;
  for(unsigned clip=0;clip<m.count&&ok;++clip){
   const Asset a=asset(m.clips[clip]);
   for(uint32_t pos=0;pos<a.bytes&&ok;){
    if(!playable(m)){ok=false;break;}
    // A high-RPM alert can interrupt lower-priority speech at a chunk boundary.
    portENTER_CRITICAL(&mux);bool urgent=pending.slots[Shifting].count&&pending.slots[Shifting].priority>m.priority;portEXIT_CRITICAL(&mux);
    if(urgent){ok=false;break;}
    unsigned samples=unsigned((a.bytes-pos)/2);if(samples>256)samples=256;
    const int gain=volume.load();
    for(unsigned i=0;i<samples;++i){int16_t sample=int16_t(uint16_t(a.pcm[pos+2*i])|(uint16_t(a.pcm[pos+2*i+1])<<8));
     stereo[2*i]=stereo[2*i+1]=int16_t(int32_t(sample)*gain/100);}
    ok=write(reinterpret_cast<uint8_t*>(stereo),samples*4);pos+=samples*2;
   }
   // Silence separates words/repeats and flushes the DMA tail without blocking UI.
   memset(stereo,0,sizeof(stereo));
   for(unsigned i=0;i<15&&ok;++i)ok=write(reinterpret_cast<uint8_t*>(stereo),sizeof(stereo));
  }
  // Flush an interrupted phrase before disabling the amplifier.
  memset(stereo,0,sizeof(stereo));
  for(unsigned i=0;i<12;++i)if(!write(reinterpret_cast<uint8_t*>(stereo),sizeof(stereo)))break;
  digitalWrite(46,LOW);
 }
}
bool begin(){
 pinMode(46,OUTPUT);digitalWrite(46,LOW);
 output.setPins(9,45,8,-1,16);output.setTimeout(100);
 if(!output.begin(I2S_MODE_STD,32000,I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO,I2S_STD_SLOT_BOTH))return false;
 // Codec init follows Waveshare's V2 example; no microphone capture is started.
 es8311_handle_t codec=es8311_create(0,ES8311_ADDRRES_0);
 if(!codec){output.end();return false;}
 const es8311_clock_config_t clock={false,false,true,32000*256,32000};
 bool ok=es8311_init(codec,&clock,ES8311_RESOLUTION_16,ES8311_RESOLUTION_16)==ESP_OK &&
         es8311_voice_volume_set(codec,85,nullptr)==ESP_OK;
 es8311_delete(codec);
 if(!ok){output.end();return false;}
 initialized=xTaskCreatePinnedToCore(worker,"voice",4096,nullptr,1,nullptr,0)==pdPASS;
 if(!initialized)output.end();return initialized;
}
void submit(Message m){if(!initialized||!volume.load())return;portENTER_CRITICAL(&mux);pending.put(m);portEXIT_CRITICAL(&mux);}
void controls(uint8_t v,bool fresh,uint8_t valid){volume.store(v);live.store(fresh);validity.store(valid);portENTER_CRITICAL(&mux);if(!fresh)pending.clearTelemetry();for(unsigned i=Temperature;i<=WaterTemperature;++i)if(!(valid&(1u<<i)))pending.slots[i].count=0;if(!v)pending=Pending{};portEXIT_CRITICAL(&mux);}
bool available(){return initialized;}
uint32_t failures(){return errors.load();}
}}
