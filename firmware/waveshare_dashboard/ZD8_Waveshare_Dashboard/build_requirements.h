#pragma once
#include <Arduino.h>
#include <esp_arduino_version.h>
#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "LAB ONLY: this sketch requires ESP32-S3, never the vehicle ESP32."
#endif
#if ESP_ARDUINO_VERSION_MAJOR != 3 || ESP_ARDUINO_VERSION_MINOR != 3 || (ESP_ARDUINO_VERSION_PATCH != 12 && ESP_ARDUINO_VERSION_PATCH != 13)
#error "Use ESP32 Arduino core 3.3.13 (v0.3.7 build) or 3.3.12 (prior baseline)."
#endif
#if ARDUINO_USB_CDC_ON_BOOT != 1 || ARDUINO_USB_MODE != 1
#error "Requires hardware USB CDC enabled on boot."
#endif

#ifndef BOARD_HAS_PSRAM
#error "Requires PSRAM enabled: Tools > PSRAM > Enabled (Waveshare) or OPI PSRAM (ESP32S3 Dev Module)."
#endif
