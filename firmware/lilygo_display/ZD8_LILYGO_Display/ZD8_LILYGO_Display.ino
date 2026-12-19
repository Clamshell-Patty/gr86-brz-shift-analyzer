// ZD8 LILYGO display v0.5.25, 2026-12-19, two cores: core 0 takes every gateway packet (and all USB) as it arrives and pushes the reading to the phone at once; core 1 draws the LCD frames and runs the knob, shift lights and buttons; Alcy2 anime gauge start page with random-angle Hi~! boot splash, per-pose blinking, animations, heel-and-toe spin, CAN 0x13B G-meter (0.4 g deadzone), ABS/TC dialogue boxes and global EyeSight BRAKE overlay; slosh-rejected fuel display model with thermal compensation and NVS persistence; full-range perceptual LCD knob dimming; live APA102 shift lights (/leds: 20-LED startup animation with On/Off toggle, Fill4k + Adaptive Downshift mode, live ABS/TC channels, pure RGB sliders, 4 saved presets); cruise stalk control; WebSocket phone cluster with .ZD8 logger + event flags (/logws) and 93 decoded CAN readings. LILYGO T-Display-S3 USB replay and phone remote.
// Open this sketch with all its sibling files. The receiver entry points are in main.cpp.
#include <Arduino.h>
#include <WiFi.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <Preferences.h>
