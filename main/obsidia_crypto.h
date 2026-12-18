#pragma once
/*
 * OBSIDIA — Tiny self-contained crypto primitives for the LoRa mesh stack.
 * AES-128 (encrypt + decrypt, ECB/CTR), SHA-256 and HMAC-SHA256.
 * No mbedTLS / PSA dependency, so the API cannot drift between ESP-IDF releases.
 * Host-testable: see tools/test_crypto.c.
 */
#include <stddef.h>
#include <stdint.h>

void obs_aes128_encrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);
void obs_aes128_decrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);

/* AES-128-CTR with a full 128-bit big-endian counter (Meshtastic / mbedTLS semantics). */
void obs_aes128_ctr(const uint8_t key[16], const uint8_t iv[16],
                    const uint8_t *in, uint8_t *out, size_t len);

void obs_sha256(const uint8_t *data, size_t len, uint8_t out[32]);
void obs_hmac_sha256(const uint8_t *key, size_t key_len,
                     const uint8_t *data, size_t len, uint8_t out[32]);
