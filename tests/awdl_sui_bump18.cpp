// awdl18 (include/AWDLSuiBump18.hpp): our outgoing SUI changes when the service records change and periodically, and
// the awdl17 census (AWDLPktDiag17.hpp) then counts SUI changes > 0 on the frames.
#include <AWDLSuiBump18.hpp>
#include <AWDLPktDiag17.hpp>
#include <assert.h>
#include <stdio.h>

using namespace ItlAWDL;

// MI TLVs: TLV 2 (one record, value byte v), TLV 6 (SUI sui), TLV 4 filler
static size_t mi(uint8_t *b, uint8_t v, uint16_t sui, bool withSvc = true) {
    size_t o = 0;
    b[o++] = 4; b[o++] = 2; b[o++] = 0; b[o++] = 9; b[o++] = 9;
    if (withSvc) { b[o++] = 2; b[o++] = 3; b[o++] = 0; b[o++] = 0x11; b[o++] = v; b[o++] = 0x22; }
    b[o++] = 6; b[o++] = 5; b[o++] = 0; b[o++] = 0xaa; b[o++] = 0xbb; b[o++] = 0xcc;
    b[o++] = uint8_t(sui); b[o++] = uint8_t(sui >> 8);
    return o;
}
static uint16_t suiOf(const uint8_t *b, size_t n) {
    for (size_t o = 0; o + 3 <= n;) { size_t l = b[o + 1] | b[o + 2] << 8; if (b[o] == 6) return uint16_t(b[o + 6] | b[o + 7] << 8); o += 3 + l; }
    return 0xffff;
}
// whole action frame around TLVs, for the census
static size_t frame(uint8_t *f, const uint8_t *tlv, size_t n) {
    memset(f, 0, 40); f[0] = 0xd0; f[24] = 0x7f; f[26] = 0x17; f[27] = 0xf2; f[28] = 8; f[30] = 3;
    memcpy(f + 40, tlv, n); return 40 + n;
}

int main() {
    SuiBumpState s; memset(&s, 0, sizeof(s));
    ActCensus17 c; memset(&c, 0, sizeof(c));
    uint8_t b[64], f[128];
    const uint64_t P = 2000000;
    uint64_t t = 1000;
    // unchanged template, no period: SUI never moves (the stage 13 situation)
    SuiBumpState z; memset(&z, 0, sizeof(z));
    for (int i = 0; i < 10; ++i) { size_t n = mi(b, 1, 7); assert(!suiBumpApply(b, n, z, t + i * 100000, 0)); assert(suiOf(b, n) == 7); }
    // with a period: first frame primes, later frames bump every P
    size_t n = mi(b, 1, 7); assert(!suiBumpApply(b, n, s, t, P)); c.note(kAdTx, parseAwdlAction17(f, frame(f, b, n)), t);
    n = mi(b, 1, 7); assert(!suiBumpApply(b, n, s, t + 1000000, P)); assert(suiOf(b, n) == 7);
    c.note(kAdTx, parseAwdlAction17(f, frame(f, b, n)), t);
    n = mi(b, 1, 7); assert(suiBumpApply(b, n, s, t + P + 1, P)); assert(suiOf(b, n) == 8 && s.periodicBumps == 1);
    c.note(kAdTx, parseAwdlAction17(f, frame(f, b, n)), t);
    assert(c.suiChanges[kAdTx] == 1);
    // the same SUI is kept until the next period
    n = mi(b, 1, 7); assert(suiBumpApply(b, n, s, t + P + 500, P)); assert(suiOf(b, n) == 8);
    // records change, template SUI doesn't: bump at once
    n = mi(b, 2, 7); assert(suiBumpApply(b, n, s, t + P + 600, P)); assert(suiOf(b, n) == 9 && s.contentBumps == 1);
    c.note(kAdTx, parseAwdlAction17(f, frame(f, b, n)), t);
    assert(c.suiChanges[kAdTx] == 2);
    // the template's own SUI changes: counted, offset kept, no extra bump
    n = mi(b, 3, 20); assert(suiBumpApply(b, n, s, t + P + 700, P)); assert(suiOf(b, n) == 22 && s.templateChanges == 1);
    assert(s.contentBumps == 1);
    // no service records: never touched
    n = mi(b, 3, 20, false); assert(!suiBumpApply(b, n, s, t + 10 * P, P)); assert(suiOf(b, n) == 20);
    // wrap never yields 0
    SuiBumpState w; memset(&w, 0, sizeof(w));
    n = mi(b, 1, 0xffff); suiBumpApply(b, n, w, 0, P);
    n = mi(b, 1, 0xffff); assert(suiBumpApply(b, n, w, P, P)); assert(suiOf(b, n) == 1);
    // no TLV 6 / truncated / null
    uint8_t x[5] = {2, 2, 0, 1, 1}; assert(!suiBumpApply(x, 5, w, 0, P) && w.noSui == 1);
    uint8_t y[4] = {6, 9, 0, 1}; assert(!suiBumpApply(y, 4, w, 0, P));
    assert(!suiBumpApply(nullptr, 4, w, 0, P));
    printf("awdl_sui_bump18: ok (census sui changes %u)\n", c.suiChanges[kAdTx]);
    return 0;
}
