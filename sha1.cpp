#include "sha1.h"

#include <cstdint>

static inline uint32_t rol(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

// Process one 64-byte block and update the running state h[0..4].
static void process_block(const unsigned char *b, uint32_t h[5]) {
    uint32_t w[80];
    for (int t = 0; t < 16; t++) {
        w[t] = ((uint32_t)b[4 * t] << 24) | ((uint32_t)b[4 * t + 1] << 16) |
               ((uint32_t)b[4 * t + 2] << 8) | (uint32_t)b[4 * t + 3];
    }
    for (int t = 16; t < 80; t++) w[t] = rol(w[t - 3] ^ w[t - 8] ^ w[t - 14] ^ w[t - 16], 1);

    uint32_t a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4];
    for (int t = 0; t < 80; t++) {
        uint32_t f, k;
        if (t < 20)      { f = (bb & c) | (~bb & d);            k = 0x5A827999; }
        else if (t < 40) { f = bb ^ c ^ d;                      k = 0x6ED9EBA1; }
        else if (t < 60) { f = (bb & c) | (bb & d) | (c & d);   k = 0x8F1BBCDC; }
        else             { f = bb ^ c ^ d;                      k = 0xCA62C1D6; }
        uint32_t tmp = rol(a, 5) + f + e + k + w[t];
        e = d; d = c; c = rol(bb, 30); bb = a; a = tmp;
    }
    h[0] += a; h[1] += bb; h[2] += c; h[3] += d; h[4] += e;
}

std::string sha1_raw(const std::string &data) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    const unsigned char *p = reinterpret_cast<const unsigned char *>(data.data());
    size_t n = data.size();
    size_t full = n / 64;
    for (size_t i = 0; i < full; i++) process_block(p + i * 64, h);

    // Padding: remaining bytes + 0x80 + zeros + 64-bit big-endian bit length.
    unsigned char tail[128] = {0};
    size_t rem = n - full * 64;
    for (size_t i = 0; i < rem; i++) tail[i] = p[full * 64 + i];
    tail[rem] = 0x80;
    size_t tail_len = (rem < 56) ? 64 : 128;
    uint64_t bits = (uint64_t)n * 8;
    for (int i = 0; i < 8; i++) tail[tail_len - 1 - i] = (unsigned char)((bits >> (8 * i)) & 0xff);
    process_block(tail, h);
    if (tail_len == 128) process_block(tail + 64, h);

    std::string out(20, '\0');
    for (int i = 0; i < 5; i++)
        for (int j = 0; j < 4; j++) out[i * 4 + j] = (char)((h[i] >> (24 - 8 * j)) & 0xff);
    return out;
}

std::string sha1_hex(const std::string &data) {
    static const char *digits = "0123456789abcdef";
    std::string raw = sha1_raw(data), hex;
    for (unsigned char c : raw) {
        hex.push_back(digits[c >> 4]);
        hex.push_back(digits[c & 15]);
    }
    return hex;
}
