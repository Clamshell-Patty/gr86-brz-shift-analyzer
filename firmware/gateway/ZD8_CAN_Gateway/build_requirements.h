#pragma once
#include <Arduino.h>
#include <esp_arduino_version.h>
#if !((ESP_ARDUINO_VERSION_MAJOR == 2 && ESP_ARDUINO_VERSION_MINOR == 0 && ESP_ARDUINO_VERSION_PATCH == 14) || (ESP_ARDUINO_VERSION_MAJOR == 3 && ESP_ARDUINO_VERSION_MINOR == 3 && ESP_ARDUINO_VERSION_PATCH == 12))
#error "This source targets ESP32 core 3.3.12 or legacy 2.0.14; see docs/guides/arduino-setup.md."
#endif
#if !defined(CONFIG_IDF_TARGET_ESP32)
#error "Wrong chip target for ZD8_CAN_Gateway_v0_3_0_2026_11_15; check the board selection before uploading."
#endif
