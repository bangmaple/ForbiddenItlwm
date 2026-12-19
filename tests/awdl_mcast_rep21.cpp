// awdl21 (include/AWDLMcastRep21.hpp): mDNS group frames repeated once per later window, bounded in count and age.
#include <AWDLMcastRep21.hpp>
#include <assert.h>
#include <stdio.h>

using namespace ItlAWDL;

static size_t frame(uint8_t *f, bool mdnsDst, uint16_t port, bool response) {
    memset(f, 0, 200);
    f[0] = 0x08;
    const uint8_t mdns[6] = {0x33, 0x33, 0, 0, 0, 0xfb}, other[6] = {0x33, 0x33, 0, 0, 0, 1};
    memcpy(f + 4, mdnsDst ? mdns : other, 6);
    const uint8_t sa[6] = {0x02, 1, 2, 3, 4, 5}, bssid[6] = {0, 0x25, 0, 0xff, 0x94, 0x73};
    memcpy(f + 10, sa, 6); memcpy(f + 16, bssid, 6);
    const uint8_t llc[16] = {0xaa, 0xaa, 3, 0, 0x17, 0xf2, 8, 0, 3, 4, 0, 1, 0, 0, 0x86, 0xdd};
    memcpy(f + 24, llc, 16);
    uint8_t *ip = f + 40;
    ip[0] = 0x60; ip[5] = 20; ip[6] = 17; ip[7] = 255;
    ip[40] = uint8_t(port >> 8); ip[41] = uint8_t(port); ip[42] = uint8_t(port >> 8); ip[43] = uint8_t(port);
    ip[50] = response ? 0x84 : 0;
    return 40 + 40 + 20;
}

int main() {
    uint8_t f[200];
    assert(isMdnsGroupFrame21(f, frame(f, true, 5353, false)));
    assert(isMdnsGroupFrame21(f, frame(f, true, 5353, true)));
    assert(!isMdnsGroupFrame21(f, frame(f, false, 5353, false)));
    assert(!isMdnsGroupFrame21(f, frame(f, true, 7000, false)));
    assert(!isMdnsGroupFrame21(f, 30) && !isMdnsGroupFrame21(nullptr, 100));
    McastRep21 r; memset(&r, 0, sizeof(r));
    assert(r.add(5, 1, 0) == -1 && r.captured == 0);            // N < 2: off
    const int s = r.add(5, 3, 1000);                             // sent in window 5, 2 more windows
    assert(s == 0 && r.captured == 1);
    assert(r.due(0, 5, 2000) == 0);                              // not again in the same window
    assert(r.due(0, 6, 3000) == 1 && !r.noteSent(0, 6));
    assert(r.due(0, 6, 3500) == 0);                              // once per window
    assert(r.due(0, 7, 4000) == 1 && r.noteSent(0, 7));          // last repeat frees it
    assert(r.due(0, 8, 5000) == 0 && r.repeated == 2);
    // age limit
    assert(r.add(9, 4, 10) == 0);
    assert(r.due(0, 10, 10 + kMcastRepMaxAgeUS + 1) == 2);
    r.drop(0); assert(r.expired == 1 && r.due(0, 11, 0) == 0);
    // full
    for (unsigned i = 0; i < kMcastRepSlots; ++i) assert(r.add(1, 2, 0) == int(i));
    assert(r.add(1, 2, 0) == -1 && r.full == 1);
    assert(r.due(kMcastRepSlots, 1, 0) == 0);
    printf("awdl_mcast_rep21: ok\n");
    return 0;
}
