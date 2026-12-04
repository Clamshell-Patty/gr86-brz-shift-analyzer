// ZD8 LILYGO display v0.5.12, 2026-12-04, two cores: core 0 takes every gateway packet (and all USB) as it arrives and pushes the reading to the phone at once; core 1 draws the LCD frames and runs the knob, shift lights and buttons, and pushes only what changed without a packet (demo drive, phone setting, link state, 250 ms keep-alive); WebSocket push to the phone cluster with polling as the fallback; TCP_NODELAY phone replies; cluster home page with left-third pages and right-third menu; shift light bench test. LILYGO T-Display-S3 USB replay and phone remote.
// Open this sketch with all its sibling files. The receiver entry points are in main.cpp.
#include <Arduino.h>
#include <WiFi.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <Preferences.h>
