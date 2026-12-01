// Generated sketch copy of the gateway application. Keep in step with the other sketches.
#include "build_requirements.h"
// Vehicle-facing capture: CAN receive only. Radio is the only data transmitter.
#include <Arduino.h>
#include <WiFi.h>
#include <driver/twai.h>
#include <esp_system.h>
#include <esp_idf_version.h>
#include <freertos/semphr.h>
#include "capture_protocol.h"
#include "radio_link.h"
#include "broadcast_crypto.h"
#include "gateway_leds.h"

using namespace zd8;
static QueueHandle_t capture_queue;
static SemaphoreHandle_t send_done;
static portMUX_TYPE counters_lock = portMUX_INITIALIZER_UNLOCKED;
static uint32_t received = 0, rejected = 0, capture_drops = 0, last_source = 0;
static uint32_t enqueue_failures = 0, callback_failures = 0;
static bool source_seen = false, can_ready = false, radio_ready = false;
static uint64_t session;
static uint32_t sequence = 0, last_send = 0, sent_at = 0;
static bool in_flight = false, radio_stalled = false;
static uint8_t wire[broadcast::kMax], plain[kMaxPacket], nonce_boot[12];
static broadcast::Cipher cipher;
static Packet batch;
static constexpr uint8_t kLinkLedPin = 26, kCanLedPin = 27;
static bool startup_failed = false;
static uint32_t last_led_update = 0;

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
static void on_sent(const esp_now_send_info_t *, esp_now_send_status_t result) {
#else
static void on_sent(const uint8_t *, esp_now_send_status_t result) {
#endif
  portENTER_CRITICAL(&counters_lock);
  // Broadcast completion describes local transmission, not recipient availability.
  if (result != ESP_NOW_SEND_SUCCESS) ++callback_failures;
  portEXIT_CRITICAL(&counters_lock);
  xSemaphoreGive(send_done);
}

static void update_leds() {
  const uint32_t tick = millis();
  if (elapsed(tick, last_led_update) < 50u) return;
  last_led_update = tick;
  GatewayLedInputs input{};
  input.configured = kPairConfigured;
  input.startup_failed = startup_failed; input.radio_stalled = radio_stalled;
  portENTER_CRITICAL(&counters_lock);
  input.delivery_seen = radio_ready; input.delivery_ok = radio_ready;
  input.delivery_ms = tick; // Green is local radio readiness, never recipient presence.
  input.source_seen = source_seen; input.source_ms = last_source;
  input.can_fault = rejected != 0 || capture_drops != 0;
  portEXIT_CRITICAL(&counters_lock);
  twai_status_info_t status{};
  if (can_ready && twai_get_status_info(&status) == ESP_OK) {
    input.can_ready = status.state == TWAI_STATE_RUNNING;
    // Preserve evidence of bus errors/receive loss until the next boot.
    input.can_fault |= status.bus_error_count != 0 || status.rx_missed_count != 0 || status.rx_overrun_count != 0;
  }
  const auto leds = gateway_leds(millis(), input);
  digitalWrite(kLinkLedPin, leds.link_on ? HIGH : LOW);
  digitalWrite(kCanLedPin, leds.can_on ? HIGH : LOW);
}

static void capture_task(void *) {
  for (;;) {
    twai_message_t msg{};
    if (twai_receive(&msg, pdMS_TO_TICKS(20)) != ESP_OK) continue;
    Frame f{};
    f.timestamp_ms = millis(); f.id = msg.identifier; f.dlc = msg.data_length_code;
    f.flags = uint8_t((msg.extd ? kExtended : 0) | (msg.rtr ? kRemote : 0));
    if (!msg.rtr && msg.data_length_code <= 8) memcpy(f.data, msg.data, msg.data_length_code);
    portENTER_CRITICAL(&counters_lock);
    ++received;
    if (msg.dlc_non_comp || !valid_frame(f)) {
      ++rejected;
      portEXIT_CRITICAL(&counters_lock);
      continue;
    }
    source_seen = true; last_source = f.timestamp_ms;
    portEXIT_CRITICAL(&counters_lock);
    if (xQueueSend(capture_queue, &f, 0) != pdTRUE) {
      portENTER_CRITICAL(&counters_lock); ++capture_drops; portEXIT_CRITICAL(&counters_lock);
    }
  }
}

static bool begin_can() {
  // v1.3/v1.3b: disable the transceiver's active-high loopback.
  digitalWrite(33, LOW); pinMode(33, OUTPUT);
  twai_general_config_t general = TWAI_GENERAL_CONFIG_DEFAULT(GPIO_NUM_5, GPIO_NUM_4, TWAI_MODE_LISTEN_ONLY);
  general.tx_queue_len = 0;
  general.rx_queue_len = 256;
  general.alerts_enabled = TWAI_ALERT_BUS_ERROR | TWAI_ALERT_RX_QUEUE_FULL;
  const twai_timing_config_t timing = TWAI_TIMING_CONFIG_500KBITS();
  const twai_filter_config_t filter = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (twai_driver_install(&general, &timing, &filter) != ESP_OK) return false;
  if (twai_start() != ESP_OK) { twai_driver_uninstall(); return false; }
  if (xTaskCreatePinnedToCore(capture_task, "can_rx", 4096, nullptr, 2, nullptr, 1) != pdPASS) {
    twai_stop(); twai_driver_uninstall(); return false;
  }
  return true;
}

void setup() {
  pinMode(kLinkLedPin, OUTPUT); digitalWrite(kLinkLedPin, LOW);
  pinMode(kCanLedPin, OUTPUT); digitalWrite(kCanLedPin, LOW);
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  Serial.printf("ZD8 gateway v0.3.0 2026-11-15; chip=ESP32; MAC=%s\n", WiFi.macAddress().c_str());
  Serial.println("LED D26: local broadcast enabled (does not indicate listeners). D27: recent CAN / fast fault blink.");
  Serial.println("Physical R switch and CAN 120 OFF required. Firmware cannot sense these states.");
  if (!kPairConfigured) { Serial.println("UNPAIRED: USB identification only; CAN disabled."); return; }
  capture_queue = xQueueCreate(1024, sizeof(Frame));
  send_done = xSemaphoreCreateBinary();
  if (!capture_queue || !send_done) { startup_failed = true; Serial.println("ERROR allocation; CAN disabled"); return; }
  radio_ready = begin_radio(true) && cipher.begin(kBroadcastKey);
  if (!radio_ready || esp_now_register_send_cb(on_sent) != ESP_OK) {
    startup_failed = true; radio_ready = false; Serial.println("ERROR radio or board identity; CAN disabled"); return;
  }
  // Wi-Fi is running: use the hardware RNG for a fresh 96-bit boot nonce.
  esp_fill_random(nonce_boot, sizeof(nonce_boot));
  session = uint64_t(get32(nonce_boot)) | (uint64_t(get32(nonce_boot + 4)) << 32);
  can_ready = begin_can();
  Serial.println(can_ready ? "CAN LISTEN_ONLY tx_queue=0 rate=500000 candidate; radio shared-key broadcast; no listener checks" : "ERROR CAN setup");
}

void loop() {
  // Runs before every early exit, including unpaired/startup/stalled states.
  update_leds();
  if (!radio_ready) { delay(20); return; }
  const uint32_t now = millis();
  if (in_flight) {
    if (xSemaphoreTake(send_done, 0) == pdTRUE) in_flight = false;
    else if (elapsed(now, sent_at) > 1000) {
      // Never send again with an unresolved callback. CAN stays receive-only.
      if (!radio_stalled) { ++enqueue_failures; radio_stalled = true; }
    }
    if (in_flight) { delay(1); return; }
  }
  if (radio_stalled) { delay(10); return; }
  while (batch.count < broadcast::kFrames && xQueueReceive(capture_queue, &batch.frames[batch.count], 0) == pdTRUE) ++batch.count;
  if (batch.count < broadcast::kFrames && elapsed(now, last_send) < (batch.count ? 5u : 1000u)) { delay(1); return; }
  // Never reuse a nonce after the 32-bit sequence counter is exhausted.
  if (sequence == UINT32_MAX) { radio_stalled = true; ++enqueue_failures; return; }
  batch.session = session; batch.sequence = sequence++; batch.uptime_ms = now;
  batch.flags = can_ready ? kCanReady : 0;
  portENTER_CRITICAL(&counters_lock);
  if (source_seen) batch.flags |= kSourceSeen;
  batch.health[Received] = received; batch.health[Rejected] = rejected;
  batch.health[CaptureDrops] = capture_drops; batch.health[LastSourceMs] = last_source;
  batch.health[SendCallbackFailures] = callback_failures;
  portEXIT_CRITICAL(&counters_lock);
  batch.health[SendEnqueueFailures] = enqueue_failures;
  twai_status_info_t status{};
  if (can_ready && twai_get_status_info(&status) == ESP_OK) {
    batch.health[DriverMissed] = status.rx_missed_count;
    batch.health[DriverOverrun] = status.rx_overrun_count;
    batch.health[BusErrors] = status.bus_error_count;
    batch.health[DriverState] = uint32_t(status.state);
    if (status.state != TWAI_STATE_RUNNING) batch.flags &= ~kCanReady;
  } else { batch.flags &= ~kCanReady; batch.health[DriverState] = UINT32_MAX; }
  // Capture task may preempt this loop; snapshot time must follow its timestamps.
  batch.uptime_ms = millis();
  const size_t plain_size = encode(batch, plain, sizeof(plain));
  const size_t n = plain_size ? cipher.seal(plain, plain_size, nonce_boot, batch.sequence, wire, sizeof(wire)) : 0;
  sent_at = now; in_flight = true;
  if (!n || esp_now_send(kBroadcastMac, wire, n) != ESP_OK) {
    ++enqueue_failures; in_flight = false;
  }
  batch.count = 0; last_send = now;
  delay(1);
}
