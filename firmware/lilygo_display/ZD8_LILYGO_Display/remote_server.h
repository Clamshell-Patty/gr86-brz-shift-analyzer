#pragma once
#include <WiFi.h>
#include <Preferences.h>
#include <esp_http_server.h>
#include <esp_random.h>
#include <lwip/sockets.h>
#include <atomic>
#include "lilygo_remote.h"
#include "remote_html.h"
#include "can_replay_js.h"
#include "barlow_fonts.h"
#include "tach_html.h"
#include "cluster_html.h"
#include "led_settings.h"
#include "leds_html.h"
#include "log_ring.h"

// The IDF HTTP task can wait on a slow phone without stopping USB or panel updates.
namespace remote_server {
constexpr char network[] = "ZD8-LILYGO";
static char passphrase[17]{};
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static lilygo::Status applied;
static zd8::CanReadings appliedReadings;
static raijin::Screen appliedScreen;
static int64_t publishedViewAt=0, publishedWallAt=0;
static lilygo::Controls requested;
static uint32_t requestedId = 0, appliedId = 0;
static bool running = false;
// v0.5.9 push: phones on /ws get the /api/state JSON right after every display frame (20 a second).
// The list is touched only on the HTTP task (handshake, close and push work); the display loop reads
// the count and queues one push at a time.
static httpd_handle_t httpd = nullptr;
constexpr int kPushClients = 4;
static int pushFds[kPushClients] = {-1,-1,-1,-1};
static std::atomic<int> pushCount{0};
static std::atomic<bool> pushQueued{false};
static uint32_t pushSent = 0, pushDropped = 0;
static std::atomic<int64_t> pushedAt{0};   // ms when the last push was queued
// LED settings. The board settings and four preset slots live in NVS ("zd8-leds") as their text
// form (led_settings.h). The HTTP task changes them; the display loop picks them up by id.
static ledcfg::Settings ledBoard = ledcfg::defaults(), ledTry = ledcfg::defaults();
static uint32_t ledBoardId = 0, ledTryId = 0;
static char ledPresets[ledcfg::kSlots][ledcfg::kTextMax]{};
static bool ledStorage = false;
// phone data logger: one phone at a time on /logws gets every accepted gateway packet. Core 0 fills
// the ring (logPacket), the HTTP task empties it into binary messages (logWork). The ring never overwrites;
// a phone that falls behind loses the newest packets and the count travels in every message.
static portMUX_TYPE logLock = portMUX_INITIALIZER_UNLOCKED;
static zd8log::Ring<32768> logRing;
static zd8log::Counters logCounters;
static std::atomic<int> logFd{-1};
static std::atomic<bool> logQueued{false};
static int64_t logSentAt = 0;
static uint32_t logMessages = 0, logSendFails = 0;

inline bool pending(lilygo::Controls& settings, uint32_t& id) {
  portENTER_CRITICAL(&lock);
  id = requestedId;
  settings = requested;
  const bool changed = id != appliedId;
  portEXIT_CRITICAL(&lock);
  return changed;
}

// display loop: a cruise stalk press asks for an LCD page the same way the phone does, so the phone
// menu, the saved request and the LCD always agree. The next pending() call applies it.
inline void requestPage(lilygo::Page page) {
  portENTER_CRITICAL(&lock);
  if (requested.page != page) { requested.page = page; ++requestedId; }
  portEXIT_CRITICAL(&lock);
}

// cruise stalk: one saved preset slot as settings; false for an empty or unreadable slot.
inline bool ledPreset(unsigned slot, ledcfg::Settings& out) {
  if (slot >= ledcfg::kSlots) return false;
  static char text[ledcfg::kTextMax];   // display loop only
  portENTER_CRITICAL(&lock);
  memcpy(text, ledPresets[slot], sizeof(text));
  portEXIT_CRITICAL(&lock);
  return text[0] && ledcfg::decode(text, out);
}

// data logger, core 0: keep one accepted packet for the logging phone.
inline void logPacket(uint32_t rxMs, const uint8_t* packet, size_t length) {
  if (logFd.load() < 0) return;
  portENTER_CRITICAL(&logLock);
  logRing.push(rxMs, packet, length);
  portEXIT_CRITICAL(&logLock);
}
// HTTP task: send what the ring holds (whole records, up to 8 KB) with the newest counters.
inline void logWork(void*) {
  logQueued.store(false);
  static uint8_t message[zd8log::kMessageHeader + 8192];
  portENTER_CRITICAL(&logLock);
  zd8log::Counters c = logCounters;
  c.ringDrops = logRing.dropped;
  const size_t n = logRing.pop(message + zd8log::kMessageHeader, sizeof(message) - zd8log::kMessageHeader);
  portEXIT_CRITICAL(&logLock);
  zd8log::writeHeader(message, c);
  const int fd = logFd.load();
  if (fd < 0) return;
  if (httpd_ws_get_fd_info(httpd, fd) != HTTPD_WS_CLIENT_WEBSOCKET) { logFd.store(-1); return; }
  httpd_ws_frame_t frame{};
  frame.final = true;
  frame.type = HTTPD_WS_TYPE_BINARY;
  frame.payload = message;
  frame.len = zd8log::kMessageHeader + n;
  if (httpd_ws_send_frame_async(httpd, fd, &frame) == ESP_OK) ++logMessages;
  else { ++logSendFails; logFd.store(-1); httpd_sess_trigger_close(httpd, fd); }
}
// Core 0, after each round of packets: queue a send at 4 KB, 100 ms after the last one, or a counters-only
// message once a second so the phone sees the logger is alive.
inline void logPump(int64_t now, const zd8log::Counters& counters) {
  if (!httpd || logFd.load() < 0) return;
  portENTER_CRITICAL(&logLock);
  const uint32_t ringDrops = logCounters.ringDrops;
  logCounters = counters;
  logCounters.ringDrops = ringDrops;
  const size_t used = logRing.size();
  portEXIT_CRITICAL(&logLock);
  const int64_t since = now - logSentAt;
  if (!(used >= 4096 || (used && since >= 100) || since >= 1000) || logQueued.exchange(true)) return;
  if (httpd_queue_work(httpd, logWork, nullptr) == ESP_OK) logSentAt = now;
  else logQueued.store(false);
}
inline uint32_t logDrops() {
  portENTER_CRITICAL(&logLock);
  const uint32_t d = logRing.dropped;
  portEXIT_CRITICAL(&logLock);
  return d;
}

// Display loop: the newest board settings and the settings of the latest "try" (function demo).
inline void ledSettings(ledcfg::Settings& board, uint32_t& boardId, ledcfg::Settings& trial, uint32_t& tryId) {
  portENTER_CRITICAL(&lock);
  board = ledBoard; boardId = ledBoardId; trial = ledTry; tryId = ledTryId;
  portEXIT_CRITICAL(&lock);
}

inline void pushDrop(int fd) {
  for (int& f:pushFds) if (f==fd) { f=-1; pushCount.fetch_sub(1); }
}
// HTTP task: send the newest state to every push phone. A phone that cannot take it is closed;
// its page falls back to polling and reconnects.
inline void pushWork(void*) {
  pushQueued.store(false);
  portENTER_CRITICAL(&lock);
  const auto snapshot = applied;
  portEXIT_CRITICAL(&lock);
  static char json[lilygo::kStateJsonSize];
  lilygo::stateJson(snapshot,json);
  httpd_ws_frame_t frame{};
  frame.final=true;
  frame.type=HTTPD_WS_TYPE_TEXT;
  frame.payload=reinterpret_cast<uint8_t*>(json);
  frame.len=strlen(json);
  for (int i=0; i<kPushClients; ++i) {
    const int fd=pushFds[i];
    if (fd<0) continue;
    if (httpd_ws_get_fd_info(httpd,fd)!=HTTPD_WS_CLIENT_WEBSOCKET) { pushDrop(fd); continue; }
    if (httpd_ws_send_frame_async(httpd,fd,&frame)==ESP_OK) ++pushSent;
    else { ++pushDropped; pushDrop(fd); httpd_sess_trigger_close(httpd,fd); }
  }
}

inline void publish(const lilygo::Status& state, uint32_t id, const zd8::CanReadings& readings,
                    const raijin::Screen& screen, int64_t viewAt, int64_t wallAt, bool push = true) {
  portENTER_CRITICAL(&lock);
  applied = state;
  appliedScreen = screen;
  appliedId = id;
  appliedReadings.copyLatest(readings);
  publishedViewAt=viewAt;
  publishedWallAt=wallAt;
  portEXIT_CRITICAL(&lock);
  // One queued push at a time; if the HTTP task is behind, the next publish carries the newer state.
  // push=false only stores the state for polling and the next push (v0.5.12 LCD frames).
  if (!push) return;
  if (httpd && pushCount.load()>0 && !pushQueued.exchange(true)) {
    if (httpd_queue_work(httpd,pushWork,nullptr)==ESP_OK) pushedAt.store(wallAt);
    else pushQueued.store(false);
  }
}

inline esp_err_t state(httpd_req_t* req) {
  portENTER_CRITICAL(&lock);
  const auto snapshot = applied;
  portEXIT_CRITICAL(&lock);
  char json[lilygo::kStateJsonSize];
  lilygo::stateJson(snapshot,json);
  httpd_resp_set_type(req,"application/json");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  return httpd_resp_sendstr(req,json);
}
inline esp_err_t game(httpd_req_t* req) {
  // Static: the HTTP task runs one synchronous handler at a time; keep the copy off its stack.
  static raijin::Screen screen;
  static char json[lilygo::kGameJsonSize];
  portENTER_CRITICAL(&lock);
  const auto snapshot = applied;
  screen = appliedScreen;
  const int64_t wallAt = publishedWallAt;
  portEXIT_CRITICAL(&lock);
  if (!lilygo::gameJson(snapshot,screen,esp_timer_get_time()/1000-wallAt,json))
    return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Game state too large");
  httpd_resp_set_type(req,"application/json");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  return httpd_resp_sendstr(req,json);
}
inline esp_err_t index(httpd_req_t* req) {
  httpd_resp_set_type(req,"text/html; charset=utf-8");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  httpd_resp_set_hdr(req,"X-Frame-Options","SAMEORIGIN");   // v0.5.6: its bare views are framed by the cluster
  return httpd_resp_send(req,kRemoteHtml,sizeof(kRemoteHtml)-1);
}
// The phone tach (v0.5.0): the gauge SVG page, gzip-compressed, fed from /api/state by its own script.
inline esp_err_t tachPage(httpd_req_t* req) {
  httpd_resp_set_type(req,"text/html; charset=utf-8");
  httpd_resp_set_hdr(req,"Content-Encoding","gzip");
  httpd_resp_set_hdr(req,"Cache-Control","no-cache");
  httpd_resp_set_hdr(req,"X-Frame-Options","SAMEORIGIN");
  return httpd_resp_send(req,reinterpret_cast<const char*>(kTachHtmlGz),sizeof(kTachHtmlGz));
}
// The phone cluster: v0.5.5 framed by the Overview tab, v0.5.6 the home page (/). Its menu has Full screen,
// which hides the browser bars; /remote is the full tabbed remote and frames it back with ?embed=1.
inline esp_err_t clusterPage(httpd_req_t* req) {
  httpd_resp_set_type(req,"text/html; charset=utf-8");
  httpd_resp_set_hdr(req,"Content-Encoding","gzip");
  httpd_resp_set_hdr(req,"Cache-Control","no-cache");
  httpd_resp_set_hdr(req,"X-Frame-Options","SAMEORIGIN");
  return httpd_resp_send(req,reinterpret_cast<const char*>(kClusterHtmlGz),sizeof(kClusterHtmlGz));
}
// v0.5.9 push route. The page sends a short keep-alive text as soon as the socket opens and then about once
// a second (it keeps the socket from looking idle to the server's purge); it is read and dropped.
// v0.5.10: the phone is signed up on its first text. The core 4.0.0 server does not call this handler
// after the handshake (measured 2026-12-03: a socket open for 8 s, push=0, push_sent=0), so the GET
// branch alone never signed anyone up.
inline bool pushAdd(int fd) {
  for (int f:pushFds) if (f==fd) return true;
  for (int& f:pushFds) if (f<0) { f=fd; pushCount.fetch_add(1); return true; }
  return false;   // all push slots taken: the page keeps polling
}
inline esp_err_t ws(httpd_req_t* req) {
  const int fd=httpd_req_to_sockfd(req);
  if (req->method==HTTP_GET) return pushAdd(fd)?ESP_OK:ESP_FAIL;
  httpd_ws_frame_t frame{};
  esp_err_t result=httpd_ws_recv_frame(req,&frame,0);
  if (result!=ESP_OK || !frame.len) return result;
  uint8_t payload[16];
  if (frame.len>sizeof(payload)) return ESP_FAIL;
  frame.payload=payload;
  result=httpd_ws_recv_frame(req,&frame,frame.len);
  if (result!=ESP_OK) return result;
  return pushAdd(fd)?ESP_OK:ESP_FAIL;
}
// logger route. Like /ws, the phone signs up with its first text (sent on open, then about once a
// second as a keep-alive). The newest phone replaces an older one; its ring starts empty.
inline esp_err_t logWs(httpd_req_t* req) {
  const int fd=httpd_req_to_sockfd(req);
  if (req->method==HTTP_GET) return ESP_OK;
  httpd_ws_frame_t frame{};
  esp_err_t result=httpd_ws_recv_frame(req,&frame,0);
  if (result!=ESP_OK || !frame.len) return result;
  uint8_t payload[16];
  if (frame.len>sizeof(payload)) return ESP_FAIL;
  frame.payload=payload;
  result=httpd_ws_recv_frame(req,&frame,frame.len);
  if (result!=ESP_OK) return result;
  if (logFd.load()!=fd) {
    portENTER_CRITICAL(&logLock);
    logRing.clear();
    portEXIT_CRITICAL(&logLock);
    logFd.store(fd);
  }
  return ESP_OK;
}
inline esp_err_t catalog(httpd_req_t* req) {
  httpd_resp_set_type(req,"application/javascript; charset=utf-8");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  return httpd_resp_send(req,kCanReplayJs,sizeof(kCanReplayJs)-1);
}
// Barlow (SIL OFL 1.1) for the Alcy1 canvas, the same faces the LCD lettering was drawn from.
inline esp_err_t font(httpd_req_t* req) {
  const bool bold=req->user_ctx!=nullptr;
  httpd_resp_set_type(req,"font/ttf");
  httpd_resp_set_hdr(req,"Cache-Control","public, max-age=31536000, immutable");
  return bold?httpd_resp_send(req,reinterpret_cast<const char*>(kBarlowBold),sizeof(kBarlowBold))
             :httpd_resp_send(req,reinterpret_cast<const char*>(kBarlowSemiBold),sizeof(kBarlowSemiBold));
}
inline esp_err_t readings(httpd_req_t* req) {
  // IDF dispatches synchronous handlers on one HTTP task. Keep the raw rows off its stack.
  static zd8::CanReadings rows;
  portENTER_CRITICAL(&lock);
  const auto snapshot=applied;
  rows.copyLatest(appliedReadings);
  const int64_t clockOffset=publishedViewAt-publishedWallAt;
  portEXIT_CRITICAL(&lock);
  httpd_resp_set_type(req,"application/json");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  const auto viewAt=esp_timer_get_time()/1000+clockOffset;
  const bool ok=lilygo::readingsJson(snapshot,rows,viewAt,[&](const char* data,size_t n){
    return httpd_resp_send_chunk(req,data,n)==ESP_OK;
  });
  return ok?httpd_resp_send_chunk(req,nullptr,0):ESP_FAIL;
}
inline esp_err_t control(httpd_req_t* req) {
  char token[4], type[80], body[32];
  if (httpd_req_get_hdr_value_str(req,"X-ZD8-Remote",token,sizeof(token)) != ESP_OK ||
      strcmp(token,"1")) return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Remote header required");
  if (httpd_req_get_hdr_value_str(req,"Content-Type",type,sizeof(type)) != ESP_OK ||
      (strcmp(type,"application/x-www-form-urlencoded") &&
       strcmp(type,"application/x-www-form-urlencoded;charset=UTF-8"))) {
    return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Expected form data");
  }
  if (!req->content_len || req->content_len >= sizeof(body)) {
    return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid setting length");
  }
  size_t length = 0;
  while (length < req->content_len) {
    const int n=httpd_req_recv(req,body+length,req->content_len-length);
    if (n<=0) return ESP_FAIL;
    length+=size_t(n);
  }
  body[length]=0;
  if (strlen(body)!=length) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid setting");
  // Only the HTTP task writes requested. The display loop publishes after its panel transfer.
  portENTER_CRITICAL(&lock);
  auto next=requested;
  portEXIT_CRITICAL(&lock);
  if (!lilygo::setControl(next,body)) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Unknown setting");
  portENTER_CRITICAL(&lock);
  requested=next;
  const uint32_t id=++requestedId;
  portEXIT_CRITICAL(&lock);
  // keep the knob or slider choice and the slider level for the next start.
  if (!strncmp(body,"knob=",5) || !strncmp(body,"brightness=",11)) {
    Preferences prefs;
    if (prefs.begin("lilygo-remote",false)) {
      if (prefs.getBool("knob",!next.knob)!=next.knob) prefs.putBool("knob",next.knob);
      if (prefs.getUChar("bright",0)!=next.brightness) prefs.putUChar("bright",next.brightness);
      prefs.end();
    }
  }
  for (unsigned i=0; i<50; ++i) {
    portENTER_CRITICAL(&lock);
    const bool done=appliedId==id;
    portEXIT_CRITICAL(&lock);
    if (done) return state(req);
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  httpd_resp_set_status(req,"503 Service Unavailable");
  return httpd_resp_sendstr(req,"Display busy. Read its current state.");
}

// LED settings page (gzip of tools/phone-leds.html) and its data route.
inline esp_err_t ledsPage(httpd_req_t* req) {
  httpd_resp_set_type(req,"text/html; charset=utf-8");
  httpd_resp_set_hdr(req,"Content-Encoding","gzip");
  httpd_resp_set_hdr(req,"Cache-Control","no-cache");
  httpd_resp_set_hdr(req,"X-Frame-Options","SAMEORIGIN");
  return httpd_resp_send(req,reinterpret_cast<const char*>(kLedsHtmlGz),sizeof(kLedsHtmlGz));
}
// Six lines: the board settings, the four preset slots (empty line: empty slot), then 1 if NVS works.
inline esp_err_t ledsGet(httpd_req_t* req) {
  static char text[ledcfg::kTextMax*5+16];
  size_t n=0;
  portENTER_CRITICAL(&lock);
  const auto board=ledBoard;
  portEXIT_CRITICAL(&lock);
  n=ledcfg::encode(board,text,ledcfg::kTextMax);
  text[n++]='\n';
  for (const auto& slot:ledPresets) {
    const size_t len=strnlen(slot,ledcfg::kTextMax-1);
    memcpy(text+n,slot,len);n+=len;text[n++]='\n';
  }
  text[n++]=ledStorage?'1':'0';text[n++]='\n';
  httpd_resp_set_type(req,"text/plain; charset=utf-8");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  return httpd_resp_send(req,text,n);
}
// One change per request: op=save|try followed by a settings text, op=preset&slot=N followed by one,
// or op=clear&slot=N. The reply is the GET body, so the page shows what the board now holds.
inline esp_err_t ledsPost(httpd_req_t* req) {
  char token[4], type[80];
  static char body[ledcfg::kTextMax+32];
  if (httpd_req_get_hdr_value_str(req,"X-ZD8-Remote",token,sizeof(token)) != ESP_OK ||
      strcmp(token,"1")) return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Remote header required");
  if (httpd_req_get_hdr_value_str(req,"Content-Type",type,sizeof(type)) != ESP_OK ||
      (strcmp(type,"application/x-www-form-urlencoded") &&
       strcmp(type,"application/x-www-form-urlencoded;charset=UTF-8"))) {
    return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Expected form data");
  }
  if (!req->content_len || req->content_len >= sizeof(body))
    return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid settings length");
  size_t length=0;
  while (length<req->content_len) {
    const int n=httpd_req_recv(req,body+length,req->content_len-length);
    if (n<=0) return ESP_FAIL;
    length+=size_t(n);
  }
  body[length]=0;
  if (strlen(body)!=length) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid settings");
  int slot=-1;
  const char* rest=nullptr;
  enum { Save, Try, Preset, Clear } op;
  if (!strncmp(body,"op=save&",8)) { op=Save; rest=body+8; }
  else if (!strncmp(body,"op=try&",7)) { op=Try; rest=body+7; }
  else if ((!strncmp(body,"op=preset&slot=",15) || !strncmp(body,"op=clear&slot=",14))) {
    const bool preset=body[3]=='p';
    const char* digit=body+(preset?15:14);
    if (*digit<'0' || *digit>='0'+int(ledcfg::kSlots)) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Unknown slot");
    slot=*digit-'0';
    if (preset) { if (digit[1]!='&') return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid settings"); op=Preset; rest=digit+2; }
    else { if (digit[1]) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid settings"); op=Clear; }
  } else return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Unknown change");
  ledcfg::Settings next;
  if (op!=Clear && !ledcfg::decode(rest,next)) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid settings");
  bool stored=true;
  Preferences prefs;
  if (op==Save || op==Preset || op==Clear) {
    char key[8]="board";
    if (slot>=0) snprintf(key,sizeof(key),"p%d",slot);
    stored=ledStorage && prefs.begin("zd8-leds",false);
    if (stored) {
      stored=op==Clear ? (!prefs.isKey(key) || prefs.remove(key)) : prefs.putString(key,rest)==strlen(rest);
      prefs.end();
    }
  }
  portENTER_CRITICAL(&lock);
  if (op==Save) { ledBoard=next; ++ledBoardId; }
  else if (op==Try) {
    ledTry=next; ++ledTryId;
    requested.leds=lilygo::Leds::Show; ++requestedId;
  }
  portEXIT_CRITICAL(&lock);
  portENTER_CRITICAL(&lock);   // the stalk reads the slots from the display loop
  if (op==Preset) { strncpy(ledPresets[slot],rest,ledcfg::kTextMax-1); ledPresets[slot][ledcfg::kTextMax-1]=0; }
  else if (op==Clear) ledPresets[slot][0]=0;
  portEXIT_CRITICAL(&lock);
  if (!stored) {
    httpd_resp_set_status(req,"500 Internal Server Error");
    return httpd_resp_sendstr(req,op==Save?"Applied, but not stored: the board forgets it at power off.":"Not stored.");
  }
  return ledsGet(req);
}
// Boot: the saved board settings, else the defaults. On first use the slots get Track, Street and
// Rainbow, as in the prototype.
inline void loadLeds() {
  Preferences prefs;
  ledStorage=prefs.begin("zd8-leds",false);
  if (!ledStorage) return;
  static char text[ledcfg::kTextMax];
  ledcfg::Settings s;
  if (prefs.isKey("board") && prefs.getString("board",text,sizeof(text)) && ledcfg::decode(text,s)) ledBoard=s;
  const uint8_t initVer=prefs.getUChar("init",0);
  if (initVer<5) {
    // v0.5.26: Seed all 4 factory presets (p0 Default, p1 Track, p2 Safety, p3 Adaptive L->R) and active board settings.
    const ledcfg::Settings defs[]={ledcfg::defaults(),ledcfg::trackPreset(),ledcfg::safetyPreset(),ledcfg::adaptivePreset()};
    for (int i=0;i<4;++i) if (ledcfg::encode(defs[i],text,sizeof(text))) { char key[4]={'p',char('0'+i),0}; prefs.putString(key,text); }
    if (ledcfg::encode(defs[0],text,sizeof(text))) prefs.putString("board",text);
    ledBoard=defs[0];
    prefs.putUChar("init",5);
  }
  for (unsigned i=0;i<ledcfg::kSlots;++i) {
    char key[4]={'p',char('0'+i),0};
    ledPresets[i][0]=0;
    if (prefs.isKey(key) && prefs.getString(key,text,sizeof(text)) && ledcfg::decode(text,s)) memcpy(ledPresets[i],text,sizeof(text));
  }
  prefs.end();
  ledTry=ledBoard;
  ledBoardId=1;
}

// v0.5.7: send every reply at once. The IDF server writes the headers and the body separately; with
// Nagle on, the body waited for the phone's delayed ACK, about 40 ms per /api/state on Android
// (measured over ADB 2026-12-03: headers after 6 ms, the 610-byte body 39 ms later).
inline esp_err_t noDelay(httpd_handle_t, int fd) {
  int on=1;
  setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&on,sizeof(on));
  return ESP_OK;
}
// HTTP task, for every closed connection. With close_fn set, the server leaves closing the socket to us.
inline void closed(httpd_handle_t, int fd) {
  pushDrop(fd);
  if (logFd.load()==fd) logFd.store(-1);
  close(fd);
}
inline bool begin(uint8_t channel) {
  if (!WiFi.mode(WIFI_AP_STA)) return false;
  Preferences prefs;
  const bool storage = prefs.begin("lilygo-remote",false);
  if (!storage || !prefs.isKey("ap-pass") ||
      !prefs.getString("ap-pass",passphrase,sizeof(passphrase)) || strlen(passphrase)!=16) {
    snprintf(passphrase,sizeof(passphrase),"%08lX%08lX",
             (unsigned long)esp_random(),(unsigned long)esp_random());
    if (storage) prefs.putString("ap-pass",passphrase);
  }
  // the brightness source survives a restart. Without a saved choice the knob sets it.
  if (storage && (prefs.isKey("knob") || prefs.isKey("bright"))) {
    const uint8_t bright=prefs.getUChar("bright",0);
    const bool knob=prefs.getBool("knob",true);
    portENTER_CRITICAL(&lock);
    requested.knob=knob;
    if (bright>=1 && bright<=16) requested.brightness=bright;
    ++requestedId;
    portEXIT_CRITICAL(&lock);
  }
  if (storage) prefs.end();
  loadLeds();
  if (!WiFi.softAP(network,passphrase,channel,0,2)) return false;
  httpd_config_t config=HTTPD_DEFAULT_CONFIG();
  config.max_open_sockets=7;   // v0.5.9: Wi-Fi admits 2 phones; each may hold a push socket plus page loads; + the logger socket
  config.max_uri_handlers=16;   // fourteen routes since (LED settings), fifteen since (/logws); the IDF default is eight
  config.stack_size=8192;      // the LED settings parser and NVS writes run on the HTTP task (IDF default 4096)
  config.lru_purge_enable=true;
  config.recv_wait_timeout=2;
  config.send_wait_timeout=2;
  config.open_fn=noDelay;
  config.close_fn=closed;
  httpd_handle_t server=nullptr;
  if (httpd_start(&server,&config)!=ESP_OK) return false;
  const httpd_uri_t routes[]={{"/",HTTP_GET,clusterPage,nullptr},{"/remote",HTTP_GET,index,nullptr},
      {"/can-replay.js",HTTP_GET,catalog,nullptr},{"/api/readings",HTTP_GET,readings,nullptr},
      {"/api/state",HTTP_GET,state,nullptr},{"/api/game",HTTP_GET,game,nullptr},
      {"/barlow-600.ttf",HTTP_GET,font,nullptr},{"/barlow-700.ttf",HTTP_GET,font,(void*)1},{"/tach",HTTP_GET,tachPage,nullptr},{"/api/control",HTTP_POST,control,nullptr},
      {"/leds",HTTP_GET,ledsPage,nullptr},{"/api/leds",HTTP_GET,ledsGet,nullptr},{"/api/leds",HTTP_POST,ledsPost,nullptr},
      {"/ws",HTTP_GET,ws,nullptr,true,false,nullptr},{"/logws",HTTP_GET,logWs,nullptr,true,false,nullptr}};
  for (const auto& route:routes) {
    if (httpd_register_uri_handler(server,&route)!=ESP_OK) {
      httpd_stop(server);
      return false;
    }
  }
  httpd=server;
  return running=true;
}
} // namespace remote_server
