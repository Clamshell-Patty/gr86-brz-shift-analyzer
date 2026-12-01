#pragma once
#include "raijin_input.h"
#include <cstdio>
#include <cstring>

namespace lilygo {
// Hardware CDC can split a line at any byte. Discard damaged lines through LF.
class ReplayLines {
  char bytes[544]{};
  size_t used = 0;
  bool discard = false;
public:
  template<class Consumer> void feed(uint8_t byte, Consumer consume) {
    if (byte == '\n') {
      if (used && bytes[used-1] == '\r') --used;
      bytes[used] = 0;
      if (used || discard) consume(discard ? nullptr : bytes);
      used = 0;
      discard = false;
    } else if (byte == 0 || used >= sizeof(bytes)-1) {
      discard = true;
    } else if (!discard) {
      bytes[used++] = char(byte);
    }
  }
};

class UsbReplay {
  bool started = false;
  uint64_t lastUs = 0;
  raijin::Time firstRx = 0, lastArrival = 0;
  static int digit(char c) {
    if (c >= '0' && c <= '9') return c-'0';
    if (c >= 'a' && c <= 'f') return c-'a'+10;
    if (c >= 'A' && c <= 'F') return c-'A'+10;
    return -1;
  }
public:
  uint32_t packets = 0, frames = 0;
  bool active() const { return started; }
  // Decode on the recording's clock. Age displayed signals by time since USB
  // last delivered a packet, including after END or an unplug.
  raijin::Time viewTime(raijin::Time now) const {
    return packets ? firstRx + raijin::Time(lastUs/1000) + (now-lastArrival) : now;
  }
  raijin::Time modelTime(raijin::Time now) const {
    return started && packets ? firstRx + raijin::Time(lastUs/1000) : viewTime(now);
  }
  void begin() { started = true; packets = frames = 0; lastUs = 0; }
  void end() { started = false; }

  // P,<microseconds since first file packet>,<complete original Z8C1 packet in hex>
  bool packet(const char* line, raijin::Time now, zd8::Packet& out, raijin::Time& rx) {
    if (!started || !line || std::strncmp(line,"P,",2)) return false;
    const char* p = line+2;
    if (*p<'0' || *p>'9') return false;
    uint64_t us = 0;
    while (*p>='0' && *p<='9') {
      const unsigned d = unsigned(*p++ - '0');
      if (us > (UINT64_MAX-d)/10) return false;
      us = us*10+d;
    }
    if (*p++ != ',' || (!packets && us != 0) || us < lastUs) return false;
    if (packets && us/1000 > uint64_t(now-firstRx)+1000) return false;
    const size_t length = std::strlen(p);
    if (length%2 || length/2 < zd8::kMinPacket || length/2 > zd8::kMaxPacket) return false;
    uint8_t plain[zd8::kMaxPacket];
    for (size_t i=0; i<length/2; ++i) {
      const int high=digit(*p++), low=digit(*p++);
      if (high<0 || low<0) return false;
      plain[i]=uint8_t(high*16+low);
    }
    if (!zd8::decode(plain,length/2,out)) return false;
    if (!packets) firstRx=now;
    rx=firstRx+raijin::Time(us/1000);
    lastArrival=now;
    lastUs=us;
    ++packets;
    frames+=out.count;
    return true;
  }

  template<class Begin, class Accept, class Reply>
  bool handle(const char* line, raijin::Time now, Begin selectUsb, Accept accept, Reply reply) {
    if (line && !std::strcmp(line,"ZD8R BEGIN")) {
      selectUsb();
      begin();
      reply("ZD8R READY");
      return true;
    }
    if (!active()) return true;
    const bool ending=line && !std::strcmp(line,"ZD8R END");
    if (ending || (line && !std::strcmp(line,"ZD8R SYNC"))) {
      char result[80];
      std::snprintf(result,sizeof(result),"ZD8R %s %lu %lu",ending?"DONE":"ACK",
                    (unsigned long)packets,(unsigned long)frames);
      reply(result);
      if (ending) end();
      return true;
    }
    zd8::Packet data{};
    raijin::Time rx=0;
    if (!packet(line,now,data,rx)) {
      end();
      reply("ZD8R ERROR invalid replay packet");
      return false;
    }
    accept(data,rx);
    return true;
  }
};
} // namespace lilygo
