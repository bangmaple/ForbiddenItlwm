// awdl19 (include/AWDLSvcMulti19.hpp): per-peer service caches survive interleaved peers; the single cache doesn't.
#include <AWDLSvcMulti19.hpp>
#include <assert.h>
#include <stdio.h>

using namespace ItlAWDL;

// action frame from `who` with SUI `sui` and one TLV 2 record (value byte v)
static size_t af(uint8_t *f, const uint8_t *who, uint16_t sui, uint8_t v) {
    memset(f, 0, 128);
    f[0] = 0xd0; memcpy(f + 10, who, 6); f[24] = 0x7f; f[26] = 0x17; f[27] = 0xf2; f[28] = 8; f[30] = 3;
    size_t o = kActionTlvStart;
    f[o] = 6; f[o + 1] = 5; f[o + 6] = uint8_t(sui); f[o + 7] = uint8_t(sui >> 8); o += 8;
    f[o] = 2; f[o + 1] = 2; f[o + 3] = 0x11; f[o + 4] = v; o += 5;
    return o;
}

int main() {
    static PeerServiceCache single;
    static PeerServiceCacheSet set;
    single.clear(); memset(&set, 0, sizeof(set)); set.clearAll();
    const uint8_t a[6] = {2, 1, 1, 1, 1, 1}, b[6] = {2, 2, 2, 2, 2, 2};
    uint8_t f[128];
    uint64_t t = 1;
    for (uint8_t v = 0; v < 4; ++v) {
        size_t n = af(f, a, 7, v); single.note(a, f, n); set.forPeer(a, t++).note(a, f, n);
        n = af(f, b, 9, v); single.note(b, f, n); set.forPeer(b, t++).note(b, f, n);
    }
    assert(single.records == 1 && single.resets >= 7);          // keeps resetting
    assert(set.peers() == 2 && set.resets() == 0);
    assert(set.forPeer(a, t).records == 4 && set.forPeer(b, t).records == 4);
    // a fifth... third, fourth, fifth peer: LRU takeover
    for (uint8_t k = 3; k <= 5; ++k) { uint8_t c[6] = {2, k, k, k, k, k}; size_t n = af(f, c, 1, 0); set.forPeer(c, ++t).note(c, f, n); }
    assert(set.peers() == 4 && set.takeovers == 1);
    // the least recently used (a was touched at t, then b at t: a and b both used at the same t; the oldest goes)
    printf("awdl_svc_multi19: ok\n");
    return 0;
}
