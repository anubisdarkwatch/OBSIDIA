/* Host unit test for main/obsidia_crypto.c:
 *   cc -O2 -Imain tools/test_crypto.c main/obsidia_crypto.c -o /tmp/tc && /tmp/tc */
#include <stdio.h>
#include <string.h>
#include "obsidia_crypto.h"

static int hexeq(const uint8_t *a, const char *hex, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        unsigned v; sscanf(hex + 2 * i, "%2x", &v);
        if (a[i] != (uint8_t)v) return 0;
    }
    return 1;
}

int main(void)
{
    int fail = 0;
    uint8_t key[16], pt[16], ct[16], back[16], h[32];
    for (int i = 0; i < 16; i++) { key[i] = (uint8_t)i; pt[i] = (uint8_t)(i * 0x11); }
    obs_aes128_encrypt_block(key, pt, ct);
    if (!hexeq(ct, "69c4e0d86a7b0430d8cdb78070b4c55a", 16)) { puts("FAIL aes enc"); fail++; }
    obs_aes128_decrypt_block(key, ct, back);
    if (memcmp(back, pt, 16)) { puts("FAIL aes dec"); fail++; }
    obs_sha256((const uint8_t *)"abc", 3, h);
    if (!hexeq(h, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", 32)) { puts("FAIL sha"); fail++; }
    const char *m = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    obs_sha256((const uint8_t *)m, strlen(m), h);
    if (!hexeq(h, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", 32)) { puts("FAIL sha2"); fail++; }
    /* RFC 4231 test case 2 */
    obs_hmac_sha256((const uint8_t *)"Jefe", 4, (const uint8_t *)"what do ya want for nothing?", 28, h);
    if (!hexeq(h, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843", 32)) { puts("FAIL hmac"); fail++; }
    /* MeshCore public channel hash == 0x11 */
    const uint8_t pub[16] = {0x8b,0x33,0x87,0xe9,0xc5,0xcd,0xea,0x6a,0xc9,0xe5,0xed,0xba,0xa1,0x15,0xcd,0x72};
    obs_sha256(pub, 16, h);
    if (h[0] != 0x11) { puts("FAIL meshcore chan hash"); fail++; }
    puts(fail ? "CRYPTO TESTS FAILED" : "crypto: all tests passed");
    return fail;
}
