#pragma once
#include <stdint.h>
// Voice clips are not included in this repository. Every clip is empty, so the
// dashboard stays silent and the Audio settings have no audible effect.
// To use your own clips, see tools/pack_voice_assets.py; it replaces this file.
namespace zd8 { namespace voice {
struct Asset {const uint8_t *pcm; uint32_t bytes;};
inline Asset asset(unsigned) {return Asset{nullptr,0};}
}}
