#pragma once
#include "capture_protocol.h"
#include <mbedtls/gcm.h>

namespace zd8 { namespace broadcast {
// Z8B1 | 12 random boot bytes + 4 sequence bytes | Z8C1 ciphertext | GCM tag.
// Seven CAN frames leave room for authentication within ESP-NOW v1's 250 bytes.
constexpr size_t kHeader = 20, kTag = 16, kFrames = 7;
constexpr size_t kPlainMax = kMinPacket + 20 * kFrames;
constexpr size_t kMin = kHeader + kMinPacket + kTag, kMax = kHeader + kPlainMax + kTag;
static_assert(kMax <= 250, "Broadcast must fit ESP-NOW v1");

class Cipher {
  mbedtls_gcm_context context;
  bool ready = false;
public:
  Cipher() { mbedtls_gcm_init(&context); }
  ~Cipher() { mbedtls_gcm_free(&context); }
  Cipher(const Cipher &) = delete;
  Cipher &operator=(const Cipher &) = delete;
  bool begin(const uint8_t key[16]) {
    ready = key && mbedtls_gcm_setkey(&context, MBEDTLS_CIPHER_ID_AES, key, 128) == 0;
    return ready;
  }
  size_t seal(const uint8_t *plain, size_t n, const uint8_t boot[12],
              uint32_t seq, uint8_t *out, size_t capacity) {
    if (!ready || !plain || !boot || !out || n < kMinPacket || n > kPlainMax ||
        capacity < kHeader + n + kTag) return 0;
    memcpy(out, "Z8B1", 4); memcpy(out + 4, boot, 12); put32(out + 16, seq);
    if (mbedtls_gcm_crypt_and_tag(&context, MBEDTLS_GCM_ENCRYPT, n,
        out + 4, 16, out, kHeader, plain, out + kHeader, kTag, out + kHeader + n)) return 0;
    return kHeader + n + kTag;
  }
  size_t open(const uint8_t *wire, size_t n, uint8_t *plain, size_t capacity) {
    if (!ready || !wire || !plain || n < kMin || n > kMax || memcmp(wire, "Z8B1", 4)) return 0;
    const size_t size = n - kHeader - kTag;
    if (capacity < size) return 0;
    if (mbedtls_gcm_auth_decrypt(&context, size, wire + 4, 16, wire, kHeader,
        wire + kHeader + size, kTag, wire + kHeader, plain)) return 0;
    // Bind clear nonce fields to the authenticated inner packet identity.
    if (memcmp(plain + 8, wire + 4, 8) || get32(plain + 16) != get32(wire + 16)) {
      memset(plain, 0, size); return 0;
    }
    return size;
  }
};
}} // namespace zd8::broadcast
