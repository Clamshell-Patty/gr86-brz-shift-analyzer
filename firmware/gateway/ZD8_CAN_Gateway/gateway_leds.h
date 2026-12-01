#pragma once
#include <stdint.h>

namespace zd8 {
struct GatewayLedInputs {
  bool configured = false, startup_failed = false, radio_stalled = false;
  bool delivery_seen = false, delivery_ok = false;
  uint32_t delivery_ms = 0;
  bool can_ready = false, can_fault = false, source_seen = false;
  uint32_t source_ms = 0;
};
struct GatewayLeds { bool link_on, can_on; };

// Pure presentation only: no GPIO, radio or CAN operations.
inline GatewayLeds gateway_leds(uint32_t now, const GatewayLedInputs &s) {
  const bool fast = now % 250u < 125u;
  if (!s.configured) {
    const bool alternate = now % 1000u < 500u;
    return {alternate, !alternate};
  }
  if (s.startup_failed || s.radio_stalled) return {fast, fast};
  // A send callback confirms MAC-layer delivery, not display/app processing.
  const bool linked = s.delivery_seen && s.delivery_ok && uint32_t(now - s.delivery_ms) < 3000u;
  const bool link_on = linked || now % 1000u < 150u;
  const bool can_on = !s.can_ready || s.can_fault ? fast
    : s.source_seen && uint32_t(now - s.source_ms) < 2000u;
  return {link_on, can_on};
}
}  // namespace zd8
