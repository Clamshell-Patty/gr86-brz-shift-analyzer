#pragma once
#include <stdint.h>
#if __has_include("broadcast_local.h")
#include "broadcast_local.h"
#else
// An unprovisioned build is for USB identification only; gateway CAN stays off.
constexpr bool kPairConfigured = false;
constexpr uint8_t kGatewayMac[6]{}, kBroadcastKey[16]{};
#endif
constexpr uint8_t kRadioChannel = 6;
