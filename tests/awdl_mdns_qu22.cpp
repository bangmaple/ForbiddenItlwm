// awdl22 (include/AWDLMdnsQu22.hpp): QU set on every question of an mDNS query, UDP checksum valid afterwards.
#include <AWDLMdnsQu22.hpp>
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace ItlAWDL;

// independent check: the one's-complement sum over pseudo header + UDP (checksum included) must be 0xffff
static bool checksumOk(const uint8_t *ip, size_t n) {
    uint64_t s = 0;
    for (int i = 8; i < 40; i += 2) s += (ip[i] << 8) | ip[i + 1];
    s += n - 40; s += 17;
    for (size_t i = 40; i < n; i += 2) s += (ip[i] << 8) | (i + 1 < n ? ip[i + 1] : 0);
    while (s >> 16) s = (s & 0xffff) + (s >> 16);
    return s == 0xffff;
}

// query: _airdrop._tcp.local PTR, then <ptr to it> SRV (compression), qclass IN (0x0001)
static size_t build(uint8_t *ip, bool response, uint16_t dport, bool alreadyQu, int questions = 2) {
    memset(ip, 0, 300);
    ip[0] = 0x60; ip[6] = 17; ip[7] = 255;
    ip[8] = 0xfe; ip[9] = 0x80; ip[23] = 0x42;        // src fe80::...42
    ip[24] = 0xff; ip[25] = 0x02; ip[39] = 0xfb;      // dst ff02::fb
    uint8_t *u = ip + 40, *d = u + 8;
    size_t o = 12;
    const char *labels[] = {"_airdrop", "_tcp", "local"};
    const size_t first = o;
    for (const char *l : labels) { d[o++] = uint8_t(strlen(l)); memcpy(d + o, l, strlen(l)); o += strlen(l); }
    d[o++] = 0;
    d[o++] = 0; d[o++] = 12; d[o++] = alreadyQu ? 0x80 : 0; d[o++] = 1;
    if (questions == 2) {
        d[o++] = uint8_t(0xc0 | (first >> 8)); d[o++] = uint8_t(first);
        d[o++] = 0; d[o++] = 33; d[o++] = 0; d[o++] = 1;
    }
    d[2] = response ? 0x84 : 0; d[5] = uint8_t(questions);
    const size_t ul = 8 + o;
    u[0] = 0x14; u[1] = 0xe9; u[2] = uint8_t(dport >> 8); u[3] = uint8_t(dport);
    u[4] = uint8_t(ul >> 8); u[5] = uint8_t(ul);
    ip[4] = uint8_t(ul >> 8); ip[5] = uint8_t(ul);
    u[6] = u[7] = 0;
    uint16_t c = udp6Checksum22(ip, 40 + ul); u[6] = uint8_t(c >> 8); u[7] = uint8_t(c);
    assert(checksumOk(ip, 40 + ul));
    return 40 + ul;
}

int main() {
    uint8_t ip[300];
    size_t n = build(ip, false, 5353, false);
    MdnsQuResult22 r = mdnsSetQu22(ip, n);
    assert(r.rewritten && r.questions == 2 && r.changed == 2);
    assert(checksumOk(ip, n));
    const uint8_t *d = ip + 48;
    assert(d[12 + 21 + 2] == 0x80 && d[12 + 21 + 4 + 2 + 2] == 0x80);   // both qclass top bits
    // idempotent
    r = mdnsSetQu22(ip, n); assert(!r.rewritten && r.questions == 2 && r.changed == 0 && checksumOk(ip, n));
    // one already QU: only the other changes
    n = build(ip, false, 5353, true); r = mdnsSetQu22(ip, n); assert(r.rewritten && r.changed == 1 && checksumOk(ip, n));
    // single question, odd length payload handled
    n = build(ip, false, 5353, false, 1); r = mdnsSetQu22(ip, n); assert(r.rewritten && r.changed == 1 && checksumOk(ip, n));
    // untouched: responses, other ports, bad lengths, truncated names
    uint8_t keep[300];
    n = build(ip, true, 5353, false); memcpy(keep, ip, n); assert(!mdnsSetQu22(ip, n).rewritten && !memcmp(keep, ip, n));
    n = build(ip, false, 53, false); memcpy(keep, ip, n); assert(!mdnsSetQu22(ip, n).rewritten && !memcmp(keep, ip, n));
    n = build(ip, false, 5353, false); assert(!mdnsSetQu22(ip, n - 1).rewritten);
    n = build(ip, false, 5353, false); ip[48 + 5] = 9; memcpy(keep, ip, n);    // qdcount 9: walks off the end
    assert(!mdnsSetQu22(ip, n).rewritten && !memcmp(keep, ip, n));
    n = build(ip, false, 5353, false); ip[48 + 12] = 0x80; assert(!mdnsSetQu22(ip, n).rewritten);   // bad label type
    n = build(ip, false, 5353, false); ip[6] = 0; assert(!mdnsSetQu22(ip, n).rewritten);           // extension header
    assert(!mdnsSetQu22(nullptr, 100).rewritten && !mdnsSetQu22(ip, 50).rewritten);
    printf("awdl_mdns_qu22: ok\n");
    return 0;
}
