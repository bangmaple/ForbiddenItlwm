// awdl34 (include/AWDLActivity34.hpp): "_airdrop" in our mDNS packets.
#include <AWDLActivity34.hpp>
#include <assert.h>
#include <stdio.h>

using namespace ItlAWDL;

static size_t pkt(uint8_t *ip, const char *const *labels, unsigned n, uint16_t port, uint8_t nh = 17) {
    memset(ip, 0, 400);
    ip[0] = 0x60; ip[6] = nh;
    uint8_t *u = ip + 40, *d = u + 8;
    size_t o = 12;
    for (unsigned i = 0; i < n; ++i) { const size_t l = strlen(labels[i]); d[o++] = uint8_t(l); memcpy(d + o, labels[i], l); o += l; }
    d[o++] = 0; d[o++] = 0; d[o++] = 12; d[o++] = 0; d[o++] = 1;
    u[0] = uint8_t(port >> 8); u[1] = uint8_t(port); u[2] = 0x14; u[3] = 0xe9;
    const size_t ul = 8 + o; u[4] = uint8_t(ul >> 8); u[5] = uint8_t(ul); ip[4] = uint8_t(ul >> 8); ip[5] = uint8_t(ul);
    return 40 + ul;
}

int main() {
    uint8_t ip[400];
    const char *ad[] = {"_airdrop", "_tcp", "local"}, *ap[] = {"_airplay-p2p", "_tcp", "local"},
               *inst[] = {"abcdef012345", "_airdrop", "_tcp", "local"}, *near[] = {"airdrop", "_tcp", "local"};
    assert(mdnsNamesAirdrop34(ip, pkt(ip, ad, 3, 5353)));
    assert(mdnsNamesAirdrop34(ip, pkt(ip, inst, 4, 5353)));        // an instance name under _airdrop
    assert(!mdnsNamesAirdrop34(ip, pkt(ip, ap, 3, 5353)));         // AirPlay's browse
    assert(!mdnsNamesAirdrop34(ip, pkt(ip, near, 3, 5353)));       // not the label
    size_t n = pkt(ip, ad, 3, 5353); ip[40 + 2] = 0; ip[40 + 3] = 53; ip[40] = 0; ip[41] = 53;
    assert(!mdnsNamesAirdrop34(ip, n));                             // not mDNS
    assert(!mdnsNamesAirdrop34(ip, pkt(ip, ad, 3, 5353, 6)));      // not UDP
    assert(!mdnsNamesAirdrop34(nullptr, 100) && !mdnsNamesAirdrop34(ip, 50));
    printf("awdl_activity34: ok\n");
    return 0;
}
