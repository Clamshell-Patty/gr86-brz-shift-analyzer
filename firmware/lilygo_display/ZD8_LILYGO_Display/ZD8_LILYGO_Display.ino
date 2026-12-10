// ZD8 LILYGO display v0.5.22, 2026-12-10, two cores: core 0 takes every gateway packet (and all USB) as it arrives and pushes the reading to the phone at once; core 1 draws the LCD frames and runs the knob, shift lights and buttons; Alcy2 anime gauge start page with per-pose blinking, animations, heel-and-toe spin and CAN 0x13B G-meter (0.4 g deadzone); live APA102 shift lights (/leds, 4 presets); Overview layout; cruise stalk control; WebSocket phone cluster with .ZD8 logger (/logws). LILYGO T-Display-S3 USB replay and phone remote.
// Open this sketch with all its sibling files. The receiver entry points are in main.cpp.
#include <Arduino.h>
#include <WiFi.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <Preferences.h>
