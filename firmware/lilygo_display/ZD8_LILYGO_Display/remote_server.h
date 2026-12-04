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

inline bool pending(lilygo::Controls& settings, uint32_t& id) {
  portENTER_CRITICAL(&lock);
  id = requestedId;
  settings = requested;
  const bool changed = id != appliedId;
  portEXIT_CRITICAL(&lock);
  return changed;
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
  if (storage) prefs.end();
  if (!WiFi.softAP(network,passphrase,channel,0,2)) return false;
  httpd_config_t config=HTTPD_DEFAULT_CONFIG();
  config.max_open_sockets=5;   // v0.5.9: Wi-Fi admits 2 phones; each may hold a push socket plus page loads
  config.max_uri_handlers=12;   // eleven routes since v0.5.9; the IDF default is eight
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
      {"/ws",HTTP_GET,ws,nullptr,true,false,nullptr}};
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
