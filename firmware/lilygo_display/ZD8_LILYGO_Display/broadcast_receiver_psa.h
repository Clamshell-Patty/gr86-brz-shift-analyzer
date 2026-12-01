#pragma once
#include "capture_protocol.h"
#include <psa/crypto.h>

namespace zd8 { namespace broadcast {
// Z8B1 uses a 16-byte nonce, the full header as AAD and a 16-byte GCM tag.
constexpr size_t kHeader = 20, kTag = 16, kFrames = 7;
constexpr size_t kPlainMax = kMinPacket + 20 * kFrames;
constexpr size_t kMin = kHeader + kMinPacket + kTag, kMax = kHeader + kPlainMax + kTag;
static_assert(kMax <= 250, "Broadcast must fit ESP-NOW v1");

class Cipher {
  psa_key_id_t keyId = PSA_KEY_ID_NULL;
public:
  Cipher() = default;
  Cipher(const Cipher &) = delete;
  Cipher &operator=(const Cipher &) = delete;
  ~Cipher() { if (keyId != PSA_KEY_ID_NULL) psa_destroy_key(keyId); }

  bool begin(const uint8_t key[16]) {
    if (keyId != PSA_KEY_ID_NULL) {
      psa_destroy_key(keyId);
      keyId = PSA_KEY_ID_NULL;
    }
    if (!key || psa_crypto_init() != PSA_SUCCESS) return false;
    psa_key_attributes_t attrs = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attrs, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attrs, 128);
    psa_set_key_usage_flags(&attrs, PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&attrs, PSA_ALG_GCM);
    const auto status = psa_import_key(&attrs, key, 16, &keyId);
    psa_reset_key_attributes(&attrs);
    return status == PSA_SUCCESS;
  }

  size_t open(const uint8_t *wire, size_t n, uint8_t *plain, size_t capacity) {
    if (keyId == PSA_KEY_ID_NULL || !wire || !plain || n < kMin || n > kMax ||
        memcmp(wire, "Z8B1", 4)) return 0;
    const size_t size = n - kHeader - kTag;
    if (capacity < size) return 0;
    size_t written = 0;
    if (psa_aead_decrypt(keyId, PSA_ALG_GCM, wire + 4, 16, wire, kHeader,
                         wire + kHeader, size + kTag, plain, size, &written) != PSA_SUCCESS ||
        written != size || memcmp(plain + 8, wire + 4, 8) ||
        get32(plain + 16) != get32(wire + 16)) {
      memset(plain, 0, size);
      return 0;
    }
    return size;
  }
};
}} // namespace zd8::broadcast
