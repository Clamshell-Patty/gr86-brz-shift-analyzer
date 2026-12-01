#pragma once
#include <Arduino.h>
#include <esp_arduino_version.h>
#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "LAB ONLY: this sketch requires ESP32-S3, never the vehicle ESP32."
#endif
#if ESP_ARDUINO_VERSION_MAJOR != 3 || ESP_ARDUINO_VERSION_MINOR != 3 || ESP_ARDUINO_VERSION_PATCH != 12
#error "Tested with ESP32 Arduino core 3.3.12."
#endif
#if ARDUINO_USB_CDC_ON_BOOT != 1 || ARDUINO_USB_MODE != 1
#error "Requires hardware USB CDC enabled on boot."
#endif
#include <TFT_eSPI.h>
#if !defined(USER_SETUP_ID) || USER_SETUP_ID != 206
#error "Requires LILYGO T-Display-S3 TFT setup 206."
#endif
