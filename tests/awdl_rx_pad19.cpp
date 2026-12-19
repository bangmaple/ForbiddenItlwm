// awdl19 (include/AWDLRxPad19.hpp): padded A-MSDU subframes are trimmed to their declared length and then parse.
#include <AWDLRxPad19.hpp>
#include <AWDLDataFrame.hpp>
#include <assert.h>
#include <stdio.h>

using namespace ItlAWDL;

// QoS AWDL data frame: header 26, [outer 8], LLC+AWDL 16, IPv6 40 + payload n, then pad bytes
static size_t build(uint8_t *f, size_t n, size_t pad, bool outer) {
    memset(f, 0, 400);
    f[0] = 0x88;
    const uint8_t da[6] = {0x02, 1, 2, 3, 4, 5}, sa[6] = {0x06, 9, 8, 7, 6, 5}, bssid[6] = {0, 0x25, 0, 0xff, 0x94, 0x73};
    memcpy(f + 4, da, 6); memcpy(f + 10, sa, 6); memcpy(f + 16, bssid, 6);
    size_t o = 26;
    const size_t inner = 16 + 40 + n;
    if (outer) { const uint8_t h[8] = {0xaa, 0xaa, 3, 0, 0, 0, uint8_t(inner >> 8), uint8_t(inner)}; memcpy(f + o, h, 8); o += 8; }
    const uint8_t llc[16] = {0xaa, 0xaa, 3, 0, 0x17, 0xf2, 8, 0, 3, 4, 0, 1, 0, 0, 0x86, 0xdd};
    memcpy(f + o, llc, 16); o += 16;
    f[o] = 0x60; f[o + 4] = uint8_t(n >> 8); f[o + 5] = uint8_t(n); f[o + 6] = 6; f[o + 7] = 64;
    f[o + 8] = 0xfe; f[o + 9] = 0x80;   // source address starts here (must not be sampled)
    o += 40 + n;
    return o + pad;
}

int main() {
    uint8_t f[400];
    DataFrameView v;
    for (int outer = 0; outer < 2; ++outer) {
        size_t len = build(f, 20, 0, outer);
        assert(parseDataFrame(f, len, false, &v) == ParseResult::Valid);
        assert(rxPadTrim19(f, len) == 0 && rxPadDelta19(f, len) == kRdExact);
        for (size_t pad = 1; pad <= 3; ++pad) {
            len = build(f, 20, pad, outer);
            assert(parseDataFrame(f, len, false, &v) != ParseResult::Valid);   // the stage 16 refusal
            const size_t t = rxPadTrim19(f, len);
            assert(t == len - pad && rxPadDelta19(f, len) == kRdPad1to3);
            assert(parseDataFrame(f, t, false, &v) == ParseResult::Valid && v.ip.length == 60);
        }
        len = build(f, 20, 5, outer); assert(rxPadTrim19(f, len) == 0 && rxPadDelta19(f, len) == kRdLong4to7);
        len = build(f, 20, 12, outer); assert(rxPadTrim19(f, len) == 0 && rxPadDelta19(f, len) == kRdLong8);
        len = build(f, 20, 0, outer); assert(rxPadDelta19(f, len - 2) == kRdShort && rxPadTrim19(f, len - 2) == 0);
    }
    // not AWDL data / too short / not IPv6
    assert(rxDeclaredLength19(nullptr, 100) == 0 && rxDeclaredLength19(f, 20) == 0);
    size_t len = build(f, 20, 2, false); f[26 + 16] = 0x45; assert(rxPadTrim19(f, len) == 0 && rxPadDelta19(f, len) == kRdUnknown);
    f[0] = 0xd0; assert(rxDeclaredLength19(f, len) == 0);
    // non-QoS header (24)
    len = build(f, 20, 2, false); memmove(f + 24, f + 26, len - 26); f[0] = 0x08; len -= 2;
    assert(rxPadTrim19(f, len) == len - 2);
    // refused-frame record: samples never reach the IPv6 addresses
    RxRefused19 r; memset(&r, 0, sizeof(r));
    len = build(f, 20, 2, false);
    r.note(f, len, uint8_t(ParseResult::Malformed), 1);
    len = build(f, 20, 2, true);
    r.note(f, len, uint8_t(ParseResult::Unsupported), 2);
    assert(r.delta[kRdPad1to3] == 2 && r.amsdu[1] == 1 && r.amsdu[2] == 1 && r.outer == 1 && r.samples == 2);
    assert(r.sample[0][16] == 0x60 && r.sample[0][23] == 64);   // IPv6 bytes 0..7 only
    for (unsigned i = 0; i < 24; ++i) assert(!(r.sample[0][i] == 0xfe && i + 1 < 24 && r.sample[0][i + 1] == 0x80));
    for (int i = 0; i < 6; ++i) r.note(f, len, 1, 0);
    assert(r.samples == 4);
    printf("awdl_rx_pad19: ok\n");
    return 0;
}
