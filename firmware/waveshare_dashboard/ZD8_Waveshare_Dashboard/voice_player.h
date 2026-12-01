#pragma once
#include "voice_logic.h"
namespace zd8 { namespace voice {
bool begin();
void submit(Message m);
void controls(uint8_t volume,bool live,uint8_t valid);
bool available();
uint32_t failures();
}}
