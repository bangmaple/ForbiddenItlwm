// awdl17 (include/AWDLPktDiag17.hpp): payload classes, other-destination classes, address history.
#include <AWDLPktDiag17.hpp>
#include <assert.h>
#include <stdio.h>

using namespace ItlAWDL;

static size_t ip6(uint8_t *b, uint8_t nh, const uint8_t *t, size_t tn, bool mcast) {
    memset(b, 0, 40);
    b[0] = 0x60; b[4] = uint8_t(tn >> 8); b[5] = uint8_t(tn); b[6] = nh; b[7] = 255;
    b[8] = 0xfe; b[9] = 0x80; b[24] = mcast ? 0xff : 0xfe; b[25] = mcast ? 0x02 : 0x80;
    memcpy(b + 40, t, tn);
    return 40 + tn;
}

static void classes() {
    uint8_t b[200], t[40];
    memset(t, 0, sizeof(t));
    t[0] = 135; assert(classifyIPv6Packet17(b, ip6(b, 58, t, 24, true)).cls == kPkNs);
    t[0] = 136; assert(classifyIPv6Packet17(b, ip6(b, 58, t, 24, false)).cls == kPkNa);
    t[0] = 133; assert(classifyIPv6Packet17(b, ip6(b, 58, t, 8, true)).cls == kPkRsRa);
    t[0] = 128; assert(classifyIPv6Packet17(b, ip6(b, 58, t, 8, false)).cls == kPkIcmpOther);
    memset(t, 0, sizeof(t));
    t[0] = 0x14; t[1] = 0xe9; t[2] = 0x14; t[3] = 0xe9;   // 5353 -> 5353
    assert(classifyIPv6Packet17(b, ip6(b, 17, t, 20, true)).cls == kPkMdnsQuery);
    t[10] = 0x84; assert(classifyIPv6Packet17(b, ip6(b, 17, t, 20, false)).cls == kPkMdnsResponse);
    memset(t, 0, sizeof(t));
    t[2] = 0x1f; t[3] = 0x90;   // dst 8080
    PktInfo17 u = classifyIPv6Packet17(b, ip6(b, 17, t, 8, false));
    assert(u.cls == kPkUdpOther && u.otherPort == 8080);
    memset(t, 0, sizeof(t));
    t[2] = 0x22; t[3] = 0x42;   // dst 8770
    t[13] = 0x02; assert(classifyIPv6Packet17(b, ip6(b, 6, t, 20, false)).cls == kPkAdSyn);
    t[13] = 0x12; assert(classifyIPv6Packet17(b, ip6(b, 6, t, 20, false)).cls == kPkAdSynAck);
    t[13] = 0x14; assert(classifyIPv6Packet17(b, ip6(b, 6, t, 20, false)).cls == kPkAdRst);
    t[13] = 0x11; assert(classifyIPv6Packet17(b, ip6(b, 6, t, 20, false)).cls == kPkAdFin);
    t[13] = 0x18; assert(classifyIPv6Packet17(b, ip6(b, 6, t, 20, false)).cls == kPkAdData);
    t[0] = 0x22; t[1] = 0x42; t[2] = 0xc0; t[3] = 0x00; t[13] = 0x12;   // from 8770: SYN-ACK
    assert(classifyIPv6Packet17(b, ip6(b, 6, t, 20, false)).cls == kPkAdSynAck);
    t[0] = 0; t[1] = 80; t[2] = 0x1b; t[3] = 0x58; t[13] = 0x02;   // dst 7000
    u = classifyIPv6Packet17(b, ip6(b, 6, t, 20, false));
    assert(u.cls == kPkTcpOther && u.otherPort == 7000);
    // hop-by-hop then ICMPv6 NS
    uint8_t hb[16] = {58, 0}; hb[8] = 135;
    assert(classifyIPv6Packet17(b, ip6(b, 0, hb, 16, true)).cls == kPkNs);
    // truncated / not IPv6
    assert(classifyIPv6Packet17(b, 39).cls == kPkOther && classifyIPv6Packet17(nullptr, 100).cls == kPkOther);
    b[0] = 0x45; assert(classifyIPv6Packet17(b, 60).cls == kPkOther);
    memset(t, 0, sizeof(t));
    assert(classifyIPv6Packet17(b, ip6(b, 6, t, 10, false)).cls == kPkOther);   // short TCP
    uint8_t ext[8] = {6, 200}; assert(classifyIPv6Packet17(b, ip6(b, 60, ext, 8, false)).cls == kPkOther);  // ext past end
}

static void counters() {
    PktDiag17 d; memset(&d, 0, sizeof(d));
    uint8_t b[200], t[40]; memset(t, 0, sizeof(t));
    t[0] = 0x14; t[1] = 0xe9; t[2] = 0x14; t[3] = 0xe9;
    d.note(kPdRxUcast, b, ip6(b, 17, t, 20, false), 5);
    d.note(kPdTxGroup, b, ip6(b, 17, t, 20, true), 6);
    t[2] = 0x22; t[3] = 0x42; t[13] = 0x02;
    d.note(kPdRxUcast, b, ip6(b, 6, t, 20, false), 7);
    d.note(kPdRxUcast, b, 10, 8);
    d.note(kPdCount, b, 60, 9);
    assert(d.n[kPdRxUcast][kPkMdnsQuery] == 1 && d.mdnsUnicastDst[kPdRxUcast] == 1);
    assert(d.n[kPdTxGroup][kPkMdnsQuery] == 1 && d.mdnsUnicastDst[kPdTxGroup] == 0);
    assert(d.n[kPdRxUcast][kPkAdSyn] == 1 && d.lastAdUS[kPdRxUcast] == 7 && d.unparsed[kPdRxUcast] == 1);
}

static void other() {
    OtherDstDiag17 o; memset(&o, 0, sizeof(o));
    const uint8_t a[6] = {0x02, 1, 2, 3, 4, 5}, b2[6] = {0x00, 1, 2, 3, 4, 6};
    o.note(true, false, true, false, a, true, 77);
    o.note(true, false, true, false, a, true, 77);
    o.note(false, true, false, true, b2, false, 77);
    assert(o.total == 3 && o.data == 2 && o.cls[kOdAwdlBssid] == 2 && o.cls[kOdOldOurs] == 2);
    assert(o.cls[kOdKnownPeer] == 1 && o.cls[kOdApBssid] == 1 && o.cls[kOdLaa] == 2);
    assert(o.hashCount[0] == 2 && o.hashCount[1] == 1 && o.hash[0] != o.hash[1]);
    assert(saltedHash16(a, 1) != saltedHash16(a, 2));
    for (uint8_t i = 10; i < 20; ++i) { uint8_t x[6] = {0, 0, 0, 0, 0, i}; o.note(false, false, false, false, x, false, 77); }
    assert(o.hashOverflow == 8);
    AddrHistory17 h; memset(&h, 0, sizeof(h));
    assert(!h.has(a));
    h.push(a); h.push(a); assert(h.count == 1 && h.has(a));
    for (uint8_t i = 0; i < 5; ++i) { uint8_t x[6] = {9, 9, 9, 9, 9, i}; h.push(x); }
    assert(h.count == 4 && !h.has(a));
    uint8_t last[6] = {9, 9, 9, 9, 9, 4}; assert(h.has(last) && !memcmp(h.a[0], last, 6));
}

static void action() {
    uint8_t f[120]; memset(f, 0, sizeof(f));
    f[0] = 0xd0; f[24] = 0x7f; f[26] = 0x17; f[27] = 0xf2; f[28] = 8; f[30] = 3;
    size_t o = 40;
    f[o] = 2; f[o + 1] = 4; o += 7;                        // service response
    f[o] = 2; f[o + 1] = 2; o += 5;                        // another
    f[o] = 6; f[o + 1] = 5; f[o + 6] = 0x34; f[o + 7] = 0x12; o += 8;   // SUI 0x1234
    ActInfo17 a = parseAwdlAction17(f, o);
    assert(a.awdl && a.subtype == 3 && a.svc == 2 && a.hasSui && a.sui == 0x1234);
    assert(!parseAwdlAction17(f, 39).awdl);
    f[o] = 2; f[o + 1] = 200; ActInfo17 t = parseAwdlAction17(f, o + 3);   // truncated TLV stops the walk
    assert(t.svc == 2);
    ActCensus17 c; memset(&c, 0, sizeof(c));
    c.note(kAdTx, a, 5);
    f[o - 2] = 0x35; c.note(kAdTx, parseAwdlAction17(f, o), 6);
    c.note(kAdRxPeer, a, 7);
    ActInfo17 none = {false, 0, 0, false, 0, 0}; c.note(kAdTx, none, 8); c.note(kAdCount, a, 9);
    assert(c.withReq[kAdTx] == 0);
    assert(c.frames[kAdTx][3] == 2 && c.withSvc[kAdTx] == 2 && c.svcRecords[kAdTx] == 4 && c.suiChanges[kAdTx] == 1);
    assert(c.frames[kAdRxPeer][3] == 1 && c.suiChanges[kAdRxPeer] == 0 && c.lastSvcUS[kAdRxPeer] == 7);
    {   // awdl23: a service request TLV (type 1)
        uint8_t g[80]; memset(g, 0, sizeof(g));
        g[0] = 0xd0; g[24] = 0x7f; g[26] = 0x17; g[27] = 0xf2; g[28] = 8; g[30] = 3;
        g[40] = 1; g[41] = 3; g[46] = 2; g[47] = 1;   // TLV 1 (3 bytes), TLV 2 (1 byte)
        ActInfo17 q = parseAwdlAction17(g, 51);
        assert(q.awdl && q.req == 1 && q.svc == 1);
        c.note(kAdTx, q, 10);
        assert(c.withReq[kAdTx] == 1 && c.reqRecords[kAdTx] == 1);
    }
    f[28] = 9; assert(!parseAwdlAction17(f, o).awdl);
}

int main() {
    action();
    classes();
    counters();
    other();
    printf("awdl_pkt_diag17: ok\n");
    return 0;
}
