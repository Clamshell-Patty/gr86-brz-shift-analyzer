#pragma once
#include <WiFi.h>
#include <Preferences.h>
#include <esp_http_server.h>
#include <esp_random.h>
#include "lilygo_remote.h"
#include "remote_html.h"
#include "can_replay_js.h"
#include "barlow_fonts.h"
#include "tach_html.h"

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

inline bool pending(lilygo::Controls& settings, uint32_t& id) {
  portENTER_CRITICAL(&lock);
  id = requestedId;
  settings = requested;
  const bool changed = id != appliedId;
  portEXIT_CRITICAL(&lock);
  return changed;
}

inline void publish(const lilygo::Status& state, uint32_t id, const zd8::CanReadings& readings,
                    const raijin::Screen& screen, int64_t viewAt, int64_t wallAt) {
  portENTER_CRITICAL(&lock);
  applied = state;
  appliedScreen = screen;
  appliedId = id;
  appliedReadings.copyLatest(readings);
  publishedViewAt=viewAt;
  publishedWallAt=wallAt;
  portEXIT_CRITICAL(&lock);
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
  httpd_resp_set_hdr(req,"X-Frame-Options","DENY");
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
  config.max_open_sockets=3;
  config.max_uri_handlers=12;   // nine routes since v0.5.0; the IDF default is eight
  config.lru_purge_enable=true;
  config.recv_wait_timeout=2;
  config.send_wait_timeout=2;
  httpd_handle_t server=nullptr;
  if (httpd_start(&server,&config)!=ESP_OK) return false;
  const httpd_uri_t routes[]={{"/",HTTP_GET,index,nullptr},
      {"/can-replay.js",HTTP_GET,catalog,nullptr},{"/api/readings",HTTP_GET,readings,nullptr},
      {"/api/state",HTTP_GET,state,nullptr},{"/api/game",HTTP_GET,game,nullptr},
      {"/barlow-600.ttf",HTTP_GET,font,nullptr},{"/barlow-700.ttf",HTTP_GET,font,(void*)1},{"/tach",HTTP_GET,tachPage,nullptr},{"/api/control",HTTP_POST,control,nullptr}};
  for (const auto& route:routes) {
    if (httpd_register_uri_handler(server,&route)!=ESP_OK) {
      httpd_stop(server);
      return false;
    }
  }
  return running=true;
}
} // namespace remote_server
