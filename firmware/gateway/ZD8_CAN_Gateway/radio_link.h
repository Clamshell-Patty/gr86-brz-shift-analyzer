#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "pair_config.h"

constexpr uint8_t kBroadcastMac[6] = {255,255,255,255,255,255};
inline bool begin_radio(bool sender) {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  uint8_t actual[6]{};
  if (esp_wifi_get_mac(WIFI_IF_STA, actual) != ESP_OK ||
      (sender && memcmp(actual, kGatewayMac, 6))) return false;
  if (esp_wifi_set_channel(kRadioChannel, WIFI_SECOND_CHAN_NONE) != ESP_OK ||
      esp_now_init() != ESP_OK) return false;
  if (!sender) return true; // Listeners never send discovery, acknowledgements or retries.
  esp_now_peer_info_t peer{};
  memcpy(peer.peer_addr, kBroadcastMac, 6);
  // ESP-NOW broadcast is unencrypted here; broadcast_crypto authenticates the payload.
  peer.channel = kRadioChannel; peer.ifidx = WIFI_IF_STA; peer.encrypt = false;
  return esp_now_add_peer(&peer) == ESP_OK;
}
