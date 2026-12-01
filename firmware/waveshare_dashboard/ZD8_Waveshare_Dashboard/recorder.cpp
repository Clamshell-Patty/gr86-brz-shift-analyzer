#include "recorder.h"
#include "capture_protocol.h"
#include <Arduino.h>
#include <SD_MMC.h>
#include <atomic>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

namespace zd8 { namespace recorder {
enum class Type : uint8_t { Start, Packet, Imu, Flag, Health, Stop };
struct Message {
  uint64_t us;
  Type type;
  uint16_t size;
  union {
    uint8_t bytes[kMaxPacket];
    float axes[6];
    uint32_t number;
    struct { float bias[3],gravity[3]; bool level_valid; Health initial; bool simulator, imu, calibrated; } meta;
    struct { Health radio; uint32_t packets, imu, flags, last_flag; } counts;
  };
};
static QueueHandle_t queue;
static std::atomic<Phase> phase{Phase::Idle};
static std::atomic<const char*> message{"READY"};
static std::atomic<uint32_t> file_id{0};
// start/stop, touch, IMU and decoded-packet producers all run in the Arduino loop.
static uint32_t flags, lost_packets, lost_imu, lost_flags;
static uint64_t start_us;
static FILE *file;
static char file_buffer[8192];
static uint32_t last_sync;
static bool mounted;

Status status() {
  return {phase.load(),file_id.load(),flags,lost_packets,lost_imu,lost_flags,message.load()};
}
static void release_card() {
  if(file) { fclose(file); file=nullptr; }
  if(mounted) { SD_MMC.end(); mounted=false; }
}
static void fail(const char *why) {
  release_card();
  message=why;
  phase=Phase::Error;
}
static bool sync_file() {
  return fflush(file)==0 && !ferror(file) && fsync(fileno(file))==0;
}
static bool open_session(const Message &m) {
  if(!SD_MMC.setPins(2,1,3) || !SD_MMC.begin("/sdcard",true,false)) {
    fail("CHECK CARD / RETRY"); return false;
  }
  mounted=true;
  for(unsigned i=0;i<8;++i) {
    const uint32_t id=esp_random() & 0x0fffffff;
    char path[32]; snprintf(path,sizeof(path),"/sdcard/R%07lX.ZD8",(unsigned long)id);
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0666);
    if(fd<0 && errno==EEXIST) continue;
    if(fd<0) break;
    file=fdopen(fd,"w");
    if(!file) { close(fd); break; }
    file_id=id;
    setvbuf(file,file_buffer,_IOFBF,sizeof(file_buffer));
    const auto &a=m.meta;
    if(fprintf(file,"ZD8REC,2,0.3.7\nSTART,%llu,%s,%u,%u,%.6f,%.6f,%.6f,%u,%.6f,%.6f,%.6f\nH,%llu,%lu,%lu,%lu,0,0,0,0\n",
         (unsigned long long)m.us,a.simulator?"simulator":"vehicle",unsigned(a.imu),unsigned(a.calibrated),
         a.bias[0],a.bias[1],a.bias[2],unsigned(a.level_valid),a.gravity[0],a.gravity[1],a.gravity[2],(unsigned long long)m.us,(unsigned long)a.initial.radio_queue_drops,
         (unsigned long)a.initial.sequence_gaps,(unsigned long)a.initial.bad_packets)<0 || !sync_file()) break;
    last_sync=millis(); message="RECORDING"; phase=Phase::Recording; return true;
  }
  fail("SD CREATE/WRITE ERROR"); return false;
}
static bool write_record(const Message &m) {
  auto t=(unsigned long long)m.us;
  if(m.type==Type::Packet) {
    static constexpr char hex[]="0123456789abcdef";
    char line[32+2*kMaxPacket];
    int pos=snprintf(line,sizeof(line),"P,%llu,",t);
    for(unsigned i=0;i<m.size;++i) {
      line[pos++]=hex[m.bytes[i]>>4]; line[pos++]=hex[m.bytes[i]&15];
    }
    line[pos++]='\n'; return fwrite(line,1,pos,file)==size_t(pos);
  }
  if(m.type==Type::Imu) {
    const float *a=m.axes;
    return fprintf(file,"I,%llu,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",t,a[0],a[1],a[2],a[3],a[4],a[5])>0;
  }
  if(m.type==Type::Flag) return fprintf(file,"E,%llu,%lu\n",t,(unsigned long)m.number)>0;
  const auto &c=m.counts;
  return fprintf(file,"%s,%llu,%lu,%lu,%lu,%lu,%lu,%lu,%lu\n",m.type==Type::Stop?"STOP":"H",t,
    (unsigned long)c.radio.radio_queue_drops,(unsigned long)c.radio.sequence_gaps,(unsigned long)c.radio.bad_packets,
    (unsigned long)c.packets,(unsigned long)c.imu,(unsigned long)c.flags,(unsigned long)c.last_flag)>0;
}
static void writer(void*) {
  Message m{};
  for(;;) {
    const bool got=xQueueReceive(queue,&m,pdMS_TO_TICKS(200))==pdTRUE;
    if(got && m.type==Type::Start) { open_session(m); continue; }
    if(!file) continue;
    if(got && !write_record(m)) { fail("SD WRITE ERROR"); continue; }
    const bool stop_now=got && m.type==Type::Stop;
    if(stop_now || uint32_t(millis()-last_sync)>=1000) {
      if(!sync_file()) { fail("SD SYNC ERROR"); continue; }
      last_sync=millis();
    }
    if(stop_now) {
      int rc=fclose(file); file=nullptr; release_card();
      if(rc!=0) { fail("SD CLOSE ERROR"); continue; }
      message="SAVED"; phase=Phase::Saved;
    }
  }
}
void begin(bool sd_pins_ready) {
  if(sd_pins_ready) queue=xQueueCreate(96,sizeof(Message));
  if(queue && xTaskCreate(writer,"sd-record",6144,nullptr,2,nullptr)==pdPASS) return;
  if(queue) { vQueueDelete(queue); queue=nullptr; }
  message=sd_pins_ready?"RECORDER MEMORY ERROR":"SD SETUP ERROR"; phase=Phase::Error;
}
void start(uint64_t us,bool sim,bool imu,bool calibrated,const float bias[3],Health initial,bool level_valid,const float gravity[3]) {
  auto before=phase.load();
  if(!queue || (before!=Phase::Idle && before!=Phase::Saved && before!=Phase::Error)) return;
  if(!phase.compare_exchange_strong(before,Phase::Opening)) return;
  flags=lost_packets=lost_imu=lost_flags=0; start_us=us; file_id=0;
  Message m{}; m.type=Type::Start; m.us=us;
  m.meta.initial=initial;m.meta.level_valid=level_valid;memcpy(m.meta.gravity,gravity,3*sizeof(float));
  m.meta.simulator=sim; m.meta.imu=imu; m.meta.calibrated=calibrated; memcpy(m.meta.bias,bias,3*sizeof(float));
  if(xQueueSend(queue,&m,0)!=pdTRUE) { message="BUSY / RETRY"; phase=Phase::Error; }
}
static void counts(Message &m,Health h) {
  m.counts={h,lost_packets,lost_imu,lost_flags,flags};
}
void stop(uint64_t us,Health h) {
  Phase active=Phase::Recording;
  if(!phase.compare_exchange_strong(active,Phase::Saving)) return;
  Message m{}; m.type=Type::Stop; m.us=us; counts(m,h);
  // The single producer always reserves one queue slot for this ordered trailer.
  configASSERT(uxQueueSpacesAvailable(queue)>0);
  xQueueSend(queue,&m,0);
}
static bool eligible(uint64_t us) { return phase==Phase::Recording && us>=start_us; }
static bool offer(const Message &m,unsigned reserve) {
  return uxQueueSpacesAvailable(queue)>reserve && xQueueSend(queue,&m,0)==pdTRUE;
}
void flag(uint64_t us) {
  if(!eligible(us)) return;
  Message m{}; m.type=Type::Flag; m.us=us; m.number=flags+1;
  if(offer(m,1)) ++flags; else ++lost_flags;
}
void packet(uint64_t us,const uint8_t *plain,uint16_t size) {
  if(!eligible(us) || size>kMaxPacket) return;
  Message m{}; m.type=Type::Packet; m.us=us; m.size=size; memcpy(m.bytes,plain,size);
  if(!offer(m,3)) ++lost_packets;
}
void motion(uint64_t us,const float a[3],const float g[3]) {
  if(!eligible(us)) return;
  Message m{}; m.type=Type::Imu; m.us=us;
  memcpy(m.axes,a,3*sizeof(float)); memcpy(m.axes+3,g,3*sizeof(float));
  if(!offer(m,3)) ++lost_imu;
}
void health(uint64_t us,Health h) {
  if(!eligible(us)) return;
  Message m{}; m.type=Type::Health; m.us=us; counts(m,h); offer(m,3);
}
}}
