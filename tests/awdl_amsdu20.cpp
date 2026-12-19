// awdl20 (include/AWDLAmsdu20.hpp): A-MSDU split; RxRefused19 samples never keep subframe-header addresses.
#include <AWDLAmsdu20.hpp>
#include <AWDLDataFrame.hpp>
#include <AWDLRxPad19.hpp>
#include <assert.h>
#include <stdio.h>

using namespace ItlAWDL;

static const uint8_t DA[6] = {0x02, 1, 2, 3, 4, 5}, SA[6] = {0x06, 9, 8, 7, 6, 5};
// AWDL subframe body: LLC+AWDL 16, IPv6 40 + n
static size_t body(uint8_t *b, size_t n) {
    const uint8_t llc[16] = {0xaa, 0xaa, 3, 0, 0x17, 0xf2, 8, 0, 3, 4, 0, 1, 0, 0, 0x86, 0xdd};
    memcpy(b, llc, 16); memset(b + 16, 0, 40 + n);
    b[16] = 0x60; b[20] = uint8_t(n >> 8); b[21] = uint8_t(n); b[22] = 6; b[23] = 64;
    return 16 + 40 + n;
}
static size_t amsdu(uint8_t *f, const size_t *ns, unsigned count, bool padLast) {
    memset(f, 0, 2048);
    f[0] = 0x88; memcpy(f + 4, DA, 6); memcpy(f + 10, SA, 6);
    const uint8_t bssid[6] = {0, 0x25, 0, 0xff, 0x94, 0x73}; memcpy(f + 16, bssid, 6);
    f[24] = 0x80;   // A-MSDU present (the driver clears it; either way)
    size_t o = 26;
    for (unsigned i = 0; i < count; ++i) {
        uint8_t b[600]; const size_t l = body(b, ns[i]);
        memcpy(f + o, DA, 6); memcpy(f + o + 6, SA, 6); f[o + 12] = uint8_t(l >> 8); f[o + 13] = uint8_t(l);
        memcpy(f + o + 14, b, l);
        o += 14 + l;
        if (i + 1 < count || padLast) o = (o - 26 + 3) / 4 * 4 + 26;
    }
    return o;
}

int main() {
    uint8_t f[2048], out[2048];
    AmsduSub20 s[kAmsduMaxSub20];
    DataFrameView v;
    const size_t ns[3] = {20, 45, 7};   // bodies 76, 101, 63: padding 0/3/... between them
    size_t len = amsdu(f, ns, 3, false);
    assert(parseDataFrame(f, len, false, &v) != ParseResult::Valid);   // the stage 22 refusal
    unsigned n = amsduSplit20(f, len, s, kAmsduMaxSub20);
    assert(n == 3);
    for (unsigned i = 0; i < n; ++i) {
        const size_t l = amsduBuild20(f, s[i], out, sizeof(out));
        assert(l == 26 + 16 + 40 + ns[i]);
        assert(parseDataFrame(out, l, false, &v) == ParseResult::Valid && v.ip.length == 40 + ns[i]);
        assert(!memcmp(out + 4, DA, 6) && !memcmp(out + 10, SA, 6) && !(out[24] & 0x80));
    }
    assert(amsduSplit20(f, amsdu(f, ns, 3, true), s, kAmsduMaxSub20) == 3);   // trailing pad after the last
    assert(amsduSplit20(f, amsdu(f, ns, 1, false), s, kAmsduMaxSub20) == 1);
    // refusals: plain frame, wrong DA, truncated, bad LLC, too many subframes, non-QoS, null
    len = amsdu(f, ns, 2, false);
    uint8_t g[2048]; memcpy(g, f, len);
    g[26] ^= 1; assert(amsduSplit20(g, len, s, kAmsduMaxSub20) == 0);
    assert(amsduSplit20(f, len - 5, s, kAmsduMaxSub20) == 0);
    memcpy(g, f, len); g[26 + 14] = 0; assert(amsduSplit20(g, len, s, kAmsduMaxSub20) == 0);
    assert(amsduSplit20(f, len, s, 1) == 0);
    memcpy(g, f, len); g[0] = 0x08; assert(amsduSplit20(g, len, s, kAmsduMaxSub20) == 0);
    assert(amsduSplit20(nullptr, len, s, kAmsduMaxSub20) == 0);
    uint8_t plain[200]; memset(plain, 0, 200); plain[0] = 0x88; memcpy(plain + 4, DA, 6); memcpy(plain + 10, SA, 6);
    body(plain + 26, 20); assert(amsduSplit20(plain, 26 + 76, s, kAmsduMaxSub20) == 0);
    assert(amsduBuild20(f, s[0], out, 10) == 0);
    // RxRefused19 samples: no DA/SA bytes from a subframe header
    RxRefused19 r; memset(&r, 0, sizeof(r));
    len = amsdu(f, ns, 2, false);
    r.note(f, len, 0, 1);
    assert(r.samples == 1);
    for (unsigned i = 0; i + 6 <= 24; ++i) assert(memcmp(r.sample[0] + i, DA, 6) && memcmp(r.sample[0] + i, SA, 6));
    assert(r.sample[0][2] == 0xaa && r.sample[0][3] == 0xaa);   // length field, then LLC
    printf("awdl_amsdu20: ok\n");
    return 0;
}
