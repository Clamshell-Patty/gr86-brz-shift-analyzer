#pragma once
#include <stdint.h>

namespace zd8 { namespace recorder {
enum class Phase : uint8_t { Idle, Opening, Recording, Saving, Saved, Error };
inline bool busy(Phase phase) {
  return phase==Phase::Opening || phase==Phase::Recording || phase==Phase::Saving;
}
struct Status {
  Phase phase = Phase::Idle;
  uint32_t file_id = 0, flags = 0, lost_packets = 0, lost_imu = 0, lost_flags = 0;
  const char *message = "READY";
};
struct Health {
  uint32_t radio_queue_drops, sequence_gaps, bad_packets;
};
void begin(bool sd_pins_ready);
Status status();
void start(uint64_t us, bool simulator, bool imu, bool calibrated, const float bias[3], Health initial, bool level_valid, const float gravity[3]);
void stop(uint64_t us, Health health);
void flag(uint64_t us);
void packet(uint64_t us, const uint8_t *plain, uint16_t size);
void motion(uint64_t us, const float acceleration[3], const float gyro[3]);
void health(uint64_t us, Health counts);
}}
