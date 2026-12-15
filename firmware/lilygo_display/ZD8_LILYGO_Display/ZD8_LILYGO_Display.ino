// ZD8 LILYGO display v0.5.23, 2026-12-15, two cores: core 0 takes every gateway packet (and all USB) as it arrives and pushes the reading to the phone at once; core 1 draws the LCD frames and runs the knob, shift lights and buttons; Alcy2 anime gauge start page with per-pose blinking (demo blink clock reset fix), animations, heel-and-toe spin and CAN 0x13B G-meter (0.4 g deadzone); full-range perceptual LCD knob dimming (step 1 + 12.5% pixel dimming at 0% to step 16 at 100%); live APA102 shift lights (/leds, 4 presets, preset toast text fix); Overview layout; cruise stalk control; WebSocket phone cluster with .ZD8 logger (/logws). LILYGO T-Display-S3 USB replay and phone remote.
// Open this sketch with all its sibling files. The receiver entry points are in main.cpp.
#include <Arduino.h>
#include <WiFi.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <Preferences.h>
